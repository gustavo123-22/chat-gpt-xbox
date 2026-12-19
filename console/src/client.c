#include "client.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>
#include <cJSON.h>

#define CONFIG_PATH_GAME "game:/chatgpt.conf"
#define CONFIG_PATH_LOCAL "chatgpt.conf"
#define MAX_URL_LENGTH 1024
#define MAX_TOKEN_LENGTH 2048
#define MAX_CA_PATH_LENGTH 512
#define MAX_CONFIG_LINE 4096
#define MAX_REQUEST_BYTES 73728
#define MAX_RESPONSE_BYTES 16384
#define MAX_MESSAGE_BYTES 12000
#define CONVERSATION_ID_CAPACITY 64
#define CONNECT_TIMEOUT_MS 10000L
#define REQUEST_TIMEOUT_MS 30000L

#define CLIENT_OK 0
#define CLIENT_ERROR (-1)

typedef struct {
    char url[MAX_URL_LENGTH];
    char token[MAX_TOKEN_LENGTH];
    char ca_file[MAX_CA_PATH_LENGTH];
    int have_url;
    int have_token;
    int have_ca_file;
} ClientConfig;

typedef struct {
    char data[MAX_RESPONSE_BYTES + 1];
    size_t length;
    int overflow;
} ResponseBuffer;

static ClientConfig g_config;
static char g_error[160] = "Cliente não inicializado";
static char g_conversation_id[CONVERSATION_ID_CAPACITY];
static int g_initialized;
static int g_curl_initialized;

static int set_error(const char *message)
{
    if (message == NULL) {
        message = "Falha no cliente HTTP";
    }
    snprintf(g_error, sizeof(g_error), "%s", message);
    return CLIENT_ERROR;
}

const char *client_last_error(void)
{
    return g_error;
}

static char *trim(char *text)
{
    char *end;
    while (*text != '\0' && isspace((unsigned char)*text)) {
        ++text;
    }
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        --end;
    }
    *end = '\0';
    return text;
}

static int has_forbidden_url_characters(const char *url)
{
    const unsigned char *p = (const unsigned char *)url;
    while (*p != '\0') {
        if (*p <= 0x20 || *p == 0x7f || *p == '\\' || *p == '?' || *p == '#') {
            return 1;
        }
        ++p;
    }
    return 0;
}

/* Accept only an HTTPS origin/base path, never URL userinfo or query/fragment. */
static int valid_backend_url(const char *url)
{
    const char *authority;
    const char *end;
    const char *p;

    if (url == NULL || strncmp(url, "https://", 8) != 0 ||
        has_forbidden_url_characters(url)) {
        return 0;
    }
    authority = url + 8;
    end = authority;
    while (*end != '\0' && *end != '/') {
        ++end;
    }
    if (end == authority) {
        return 0;
    }
    for (p = authority; p < end; ++p) {
        if (*p == '@') { /* Avoid credentials embedded in the URL. */
            return 0;
        }
    }
    return 1;
}

static int contains_configured_token(const char *text)
{
    return text != NULL && g_config.token[0] != '\0' &&
           strstr(text, g_config.token) != NULL;
}

static int copy_config_value(char *destination, size_t capacity, const char *value)
{
    size_t length = strlen(value);
    if (length == 0 || length >= capacity) {
        return 0;
    }
    memcpy(destination, value, length + 1);
    return 1;
}

static int load_config_from(const char *path, ClientConfig *config, int *opened)
{
    FILE *file;
    char line[MAX_CONFIG_LINE];
    unsigned seen = 0;

    *opened = 0;
    file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }
    *opened = 1;

    while (fgets(line, sizeof(line), file) != NULL) {
        size_t n = strlen(line);
        char *entry;
        char *equals;
        char *key;
        char *value;
        unsigned bit;
        char *target;
        size_t capacity;

        if (n > 0 && line[n - 1] != '\n' && !feof(file)) {
            fclose(file);
            return set_error("Linha de configuração excede o limite permitido");
        }
        entry = trim(line);
        if (*entry == '\0' || *entry == '#') {
            continue;
        }
        equals = strchr(entry, '=');
        if (equals == NULL) {
            fclose(file);
            return set_error("Configuração inválida: esperado chave=valor");
        }
        *equals = '\0';
        key = trim(entry);
        value = trim(equals + 1);

        if (strcmp(key, "backend_url") == 0) {
            bit = 1U;
            target = config->url;
            capacity = sizeof(config->url);
            config->have_url = 1;
        } else if (strcmp(key, "app_token") == 0) {
            bit = 2U;
            target = config->token;
            capacity = sizeof(config->token);
            config->have_token = 1;
        } else if (strcmp(key, "ca_file") == 0) {
            bit = 4U;
            target = config->ca_file;
            capacity = sizeof(config->ca_file);
            config->have_ca_file = 1;
        } else {
            fclose(file);
            return set_error("Chave desconhecida na configuração do cliente");
        }
        if ((seen & bit) != 0) {
            fclose(file);
            return set_error("Chave duplicada na configuração do cliente");
        }
        seen |= bit;
        if (!copy_config_value(target, capacity, value)) {
            fclose(file);
            return set_error("Valor de configuração ausente ou longo demais");
        }
    }
    if (ferror(file)) {
        fclose(file);
        return set_error("Não foi possível ler o arquivo de configuração");
    }
    fclose(file);

    if (!config->have_url || !config->have_token || !config->have_ca_file) {
        return set_error("Configuração incompleta: informe backend_url, app_token e ca_file");
    }
    if (!valid_backend_url(config->url)) {
        return set_error("backend_url deve ser HTTPS e não pode conter credenciais, query ou fragmento");
    }
    {
        const unsigned char *p = (const unsigned char *)config->token;
        if (*p == '\0') {
            return set_error("app_token vazio");
        }
        while (*p != '\0') {
            if (*p == '\r' || *p == '\n' || *p < 0x20 || *p == 0x7f) {
                return set_error("app_token contém caractere de controle inválido");
            }
            ++p;
        }
    }
    return CLIENT_OK;
}

static int load_config(ClientConfig *config)
{
    int opened;
    int result;

    memset(config, 0, sizeof(*config));
    result = load_config_from(CONFIG_PATH_GAME, config, &opened);
    if (opened) {
        return result;
    }
    result = load_config_from(CONFIG_PATH_LOCAL, config, &opened);
    if (!opened) {
        return set_error("Configuração não encontrada em game:/chatgpt.conf nem chatgpt.conf");
    }
    return result;
}

static size_t receive_body(char *data, size_t size, size_t count, void *userdata)
{
    ResponseBuffer *response = (ResponseBuffer *)userdata;
    size_t bytes;

    if (size != 0 && count > ((size_t)-1) / size) {
        response->overflow = 1;
        return 0;
    }
    bytes = size * count;
    if (bytes > MAX_RESPONSE_BYTES - response->length) {
        response->overflow = 1;
        return 0;
    }
    if (bytes != 0) {
        memcpy(response->data + response->length, data, bytes);
        response->length += bytes;
    }
    response->data[response->length] = '\0';
    return bytes;
}

static int append_request_headers(struct curl_slist **headers)
{
    char authorization[MAX_TOKEN_LENGTH + 32];
    struct curl_slist *updated;
    int written;

    written = snprintf(authorization, sizeof(authorization), "Authorization: Bearer %s", g_config.token);
    if (written < 0 || (size_t)written >= sizeof(authorization)) {
        return 0;
    }
    updated = curl_slist_append(*headers, authorization);
    if (updated == NULL) {
        return 0;
    }
    *headers = updated;
    updated = curl_slist_append(*headers, "Content-Type: application/json; charset=utf-8");
    if (updated == NULL) {
        return 0;
    }
    *headers = updated;
    updated = curl_slist_append(*headers, "Accept: application/json");
    if (updated == NULL) {
        return 0;
    }
    *headers = updated;
    return 1;
}

static int post_json(const char *path, const char *json, ResponseBuffer *response, long *http_status)
{
    CURL *curl;
    CURLcode code;
    struct curl_slist *headers = NULL;
    char full_url[MAX_URL_LENGTH + 160];
    size_t base_length;
    size_t path_length;
    size_t json_length;
    int written;

#define SET_REQUIRED_CURL_OPTION(option, value) \
    do { \
        code = curl_easy_setopt(curl, (option), (value)); \
        if (code != CURLE_OK) { \
            goto curl_option_error; \
        } \
    } while (0)

    if (path == NULL || json == NULL || response == NULL || http_status == NULL) {
        return set_error("Argumento interno inválido");
    }
    base_length = strlen(g_config.url);
    path_length = strlen(path);
    json_length = strlen(json);
    if (base_length + path_length + 1 > sizeof(full_url) || json_length > MAX_REQUEST_BYTES) {
        return set_error("Requisição excede o limite permitido");
    }
    written = snprintf(full_url, sizeof(full_url), "%s%s%s", g_config.url,
                       (base_length > 0 && g_config.url[base_length - 1] == '/') ? "" : "/", path);
    if (written < 0 || (size_t)written >= sizeof(full_url)) {
        return set_error("URL da requisição longa demais");
    }

    memset(response, 0, sizeof(*response));
    curl = curl_easy_init();
    if (curl == NULL) {
        return set_error("Não foi possível criar a requisição HTTPS");
    }
    if (!append_request_headers(&headers)) {
        curl_slist_free_all(headers);
        curl_easy_cleanup(curl);
        return set_error("Memória insuficiente ao preparar cabeçalhos HTTP");
    }

    /* Nunca seguir redirecionamentos ou usar proxies herdados do ambiente. */
    SET_REQUIRED_CURL_OPTION(CURLOPT_URL, full_url);
    SET_REQUIRED_CURL_OPTION(CURLOPT_PROTOCOLS_STR, "https");
    SET_REQUIRED_CURL_OPTION(CURLOPT_REDIR_PROTOCOLS_STR, "https");
    SET_REQUIRED_CURL_OPTION(CURLOPT_FOLLOWLOCATION, 0L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_MAXREDIRS, 0L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_PROXY, "");
    SET_REQUIRED_CURL_OPTION(CURLOPT_NOPROXY, "*");
    SET_REQUIRED_CURL_OPTION(CURLOPT_SSL_VERIFYPEER, 1L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_SSL_VERIFYHOST, 2L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_CAINFO, g_config.ca_file);
    SET_REQUIRED_CURL_OPTION(CURLOPT_CONNECTTIMEOUT_MS, CONNECT_TIMEOUT_MS);
    SET_REQUIRED_CURL_OPTION(CURLOPT_TIMEOUT_MS, REQUEST_TIMEOUT_MS);
    SET_REQUIRED_CURL_OPTION(CURLOPT_NOSIGNAL, 1L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_HTTPHEADER, headers);
    SET_REQUIRED_CURL_OPTION(CURLOPT_POST, 1L);
    SET_REQUIRED_CURL_OPTION(CURLOPT_POSTFIELDS, json);
    SET_REQUIRED_CURL_OPTION(CURLOPT_POSTFIELDSIZE, (long)json_length);
    SET_REQUIRED_CURL_OPTION(CURLOPT_WRITEFUNCTION, receive_body);
    SET_REQUIRED_CURL_OPTION(CURLOPT_WRITEDATA, response);
    SET_REQUIRED_CURL_OPTION(CURLOPT_VERBOSE, 0L);

    code = curl_easy_perform(curl);
    if (code == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, http_status);
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
#undef SET_REQUIRED_CURL_OPTION

    if (response->overflow) {
        return set_error("Resposta do backend excedeu o limite permitido");
    }
    if (code != CURLE_OK) {
        /* Não exponha curl_error: alguns backends/libcurl podem incluir URL ou dados. */
        return set_error("Falha de conexão HTTPS ou verificação de certificado");
    }
    if (*http_status < 200 || *http_status >= 300) {
        snprintf(g_error, sizeof(g_error), "Backend retornou HTTP %ld", *http_status);
        return CLIENT_ERROR;
    }
    return CLIENT_OK;

curl_option_error:
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
#undef SET_REQUIRED_CURL_OPTION
    return set_error("A biblioteca não conseguiu habilitar as opções HTTPS obrigatórias");
}

static cJSON *parse_response(const ResponseBuffer *response)
{
    cJSON *root;
    const char *end = NULL;
    const char *limit = response->data + response->length;
    if (response->length == 0) {
        set_error("Backend retornou resposta vazia");
        return NULL;
    }
    root = cJSON_ParseWithLengthOpts(response->data, response->length, &end, 0);
    while (root != NULL && end < limit &&
           (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n')) {
        ++end;
    }
    if (root == NULL || end != limit) {
        cJSON_Delete(root);
        set_error("Backend retornou JSON inválido");
        return NULL;
    }
    return root;
}

static int create_conversation(void)
{
    cJSON *request;
    cJSON *root;
    cJSON *id;
    char *json;
    ResponseBuffer response;
    long status = 0;
    const char *id_text;
    size_t id_length;
    size_t i;

    request = cJSON_CreateObject();
    if (request == NULL || !cJSON_AddStringToObject(request, "title", "Xbox 360")) {
        cJSON_Delete(request);
        return set_error("Memória insuficiente ao criar conversa");
    }
    json = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (json == NULL) {
        return set_error("Não foi possível codificar o JSON da conversa");
    }
    if (post_json("/v1/conversations", json, &response, &status) != CLIENT_OK) {
        cJSON_free(json);
        return CLIENT_ERROR;
    }
    cJSON_free(json);

    root = parse_response(&response);
    if (root == NULL) {
        return CLIENT_ERROR;
    }
    id = cJSON_GetObjectItemCaseSensitive(root, "id");
    if (!cJSON_IsString(id) || id->valuestring == NULL) {
        cJSON_Delete(root);
        return set_error("JSON de criação de conversa sem id válido");
    }
    id_text = id->valuestring;
    id_length = strlen(id_text);
    if (id_length == 0 || id_length >= sizeof(g_conversation_id)) {
        cJSON_Delete(root);
        return set_error("Identificador de conversa fora do limite");
    }
    for (i = 0; i < id_length; ++i) {
        unsigned char ch = (unsigned char)id_text[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') ||
              (ch >= 'A' && ch <= 'F') || ch == '-')) {
            cJSON_Delete(root);
            return set_error("Identificador de conversa inválido");
        }
    }
    memcpy(g_conversation_id, id_text, id_length + 1);
    cJSON_Delete(root);
    return CLIENT_OK;
}

int client_init(void)
{
    FILE *ca;

    g_initialized = 0;
    g_conversation_id[0] = '\0';
    memset(&g_config, 0, sizeof(g_config));
    if (load_config(&g_config) != CLIENT_OK) {
        return CLIENT_ERROR;
    }
    ca = fopen(g_config.ca_file, "rb");
    if (ca == NULL) {
        return set_error("Arquivo CA configurado não está acessível");
    }
    fclose(ca);

    if (!g_curl_initialized) {
        if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
            return set_error("Não foi possível inicializar o transporte HTTPS");
        }
        g_curl_initialized = 1;
    }
    g_initialized = 1;
    g_error[0] = '\0';
    return CLIENT_OK;
}

int client_send(const char *message, char *reply, size_t reply_capacity)
{
    size_t message_length;
    cJSON *request;
    cJSON *root;
    cJSON *reply_item;
    char *json;
    const char *reply_text;
    size_t reply_length;
    char path[160];
    int path_length;
    ResponseBuffer response;
    long status = 0;

    if (reply != NULL && reply_capacity > 0) {
        reply[0] = '\0';
    }
    if (!g_initialized) {
        return set_error("Cliente não inicializado; chame client_init primeiro");
    }
    if (message == NULL || reply == NULL || reply_capacity == 0) {
        return set_error("Argumento inválido para client_send");
    }
    message_length = strlen(message);
    if (message_length == 0 || message_length > MAX_MESSAGE_BYTES) {
        return set_error("Mensagem vazia ou acima do limite de 12000 bytes");
    }
    if (contains_configured_token(message)) {
        return set_error("Mensagem recusada por conter credencial configurada");
    }
    if (g_conversation_id[0] == '\0' && create_conversation() != CLIENT_OK) {
        return CLIENT_ERROR;
    }

    request = cJSON_CreateObject();
    if (request == NULL || !cJSON_AddStringToObject(request, "message", message)) {
        cJSON_Delete(request);
        return set_error("Memória insuficiente ao criar mensagem JSON");
    }
    json = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (json == NULL) {
        return set_error("Não foi possível codificar o JSON da mensagem");
    }
    path_length = snprintf(path, sizeof(path), "/v1/conversations/%s/messages", g_conversation_id);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        cJSON_free(json);
        return set_error("Caminho de conversa inválido");
    }
    if (post_json(path, json, &response, &status) != CLIENT_OK) {
        cJSON_free(json);
        return CLIENT_ERROR;
    }
    cJSON_free(json);

    root = parse_response(&response);
    if (root == NULL) {
        return CLIENT_ERROR;
    }
    reply_item = cJSON_GetObjectItemCaseSensitive(root, "reply");
    if (!cJSON_IsString(reply_item) || reply_item->valuestring == NULL) {
        cJSON_Delete(root);
        return set_error("JSON do backend sem campo reply válido");
    }
    reply_text = reply_item->valuestring;
    if (contains_configured_token(reply_text)) {
        cJSON_Delete(root);
        return set_error("Resposta recusada por conter credencial configurada");
    }
    reply_length = strlen(reply_text);
    if (reply_length >= reply_capacity) {
        cJSON_Delete(root);
        return set_error("Buffer de resposta insuficiente; resposta descartada");
    }
    memcpy(reply, reply_text, reply_length + 1);
    cJSON_Delete(root);
    g_error[0] = '\0';
    return CLIENT_OK;
}
