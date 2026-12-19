#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "client.h"
#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"
#include "xsdk/text.h"

#define DRAFT_CAPACITY 512
#define REPLY_CAPACITY 2048
#define ERROR_CAPACITY 256
#define DISPLAY_REPLY_CAPACITY (REPLY_CAPACITY + 32)
#define KEY_COUNT 40
#define KEY_COLUMNS 10
#define KEY_ROWS 4
#define BUFFERS 2
#define SWAP_INTERVAL 1
#define BEGIN_TIMEOUT_MS 5000
#define CLEAR_ARGB 0xFF101820u
#define COLOR_TEXT 0xFFE8EEF2u
#define COLOR_MUTED 0xFF9AAAB5u
#define COLOR_ACCENT 0xFF54D6B0u
#define COLOR_SELECTED 0xFFFFD166u
#define COLOR_ERROR 0xFFFF7777u

static const char *const virtual_keys[KEY_COUNT] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "-",
    "Z", "X", "C", "V", "B", "N", "M", "SPACE", "DEL", "SEND"
};

typedef struct {
    char draft[DRAFT_CAPACITY];
    size_t draft_length;
    char submitted[DRAFT_CAPACITY];
    char reply[REPLY_CAPACITY];
    char error[ERROR_CAPACITY];
    unsigned cursor;
    bool configured;
    bool has_exchange;
    bool exchange_ok;
    bool lowercase;
} ChatApp;

static void copy_text(char *destination, size_t capacity, const char *source)
{
    size_t i = 0;
    if (capacity == 0)
        return;
    if (source != NULL) {
        while (i + 1 < capacity && source[i] != '\0') {
            destination[i] = source[i];
            i++;
        }
    }
    destination[i] = '\0';
}

static void set_client_error(ChatApp *app, const char *fallback)
{
    const char *message = client_last_error();
    if (message == NULL || message[0] == '\0')
        message = fallback;
    copy_text(app->error, sizeof app->error, message);
}

static void append_char(ChatApp *app, char value)
{
    if (app->draft_length + 1 < sizeof app->draft) {
        app->draft[app->draft_length++] = value;
        app->draft[app->draft_length] = '\0';
    }
}

static void remove_last_char(ChatApp *app)
{
    if (app->draft_length != 0) {
        app->draft[--app->draft_length] = '\0';
    }
}

static void reconnect(ChatApp *app)
{
    app->configured = client_init() == 0;
    if (app->configured) {
        app->error[0] = '\0';
        app->has_exchange = false;
        app->exchange_ok = false;
    } else {
        set_client_error(app, "Falha ao carregar configuracao. Pressione Start para tentar de novo.");
    }
}

static void send_message(ChatApp *app)
{
    if (app->draft_length == 0) {
        copy_text(app->error, sizeof app->error, "Digite uma mensagem antes de enviar.");
        app->has_exchange = false;
        return;
    }
    if (!app->configured) {
        copy_text(app->error, sizeof app->error, "Configuracao ausente. Pressione Start para recarregar.");
        app->has_exchange = false;
        return;
    }

    copy_text(app->submitted, sizeof app->submitted, app->draft);
    app->reply[0] = '\0';
    app->error[0] = '\0';
    app->has_exchange = true;
    app->exchange_ok = client_send(app->submitted, app->reply, sizeof app->reply) == 0;
    app->reply[sizeof app->reply - 1] = '\0';

    if (app->exchange_ok) {
        app->draft_length = 0;
        app->draft[0] = '\0';
    } else {
        set_client_error(app, "Falha ao enviar. Verifique a rede e tente novamente.");
    }
}

static void activate_key(ChatApp *app)
{
    const char *key = virtual_keys[app->cursor];
    if (strcmp(key, "DEL") == 0) {
        remove_last_char(app);
    } else if (strcmp(key, "SPACE") == 0) {
        append_char(app, ' ');
    } else if (strcmp(key, "SEND") == 0) {
        send_message(app);
    } else if (key[0] != '\0') {
        char value = key[0];
        if (app->lowercase && value >= 'A' && value <= 'Z')
            value = (char)(value - 'A' + 'a');
        append_char(app, value);
    }
}

static size_t utf8_sequence_length(const unsigned char *text)
{
    const unsigned char first = text[0];
    size_t length;
    if (first < 0x80)
        return 1;
    if ((first & 0xE0) == 0xC0)
        length = 2;
    else if ((first & 0xF0) == 0xE0)
        length = 3;
    else if ((first & 0xF8) == 0xF0)
        length = 4;
    else
        return 1;

    for (size_t i = 1; i < length; i++) {
        if (text[i] == '\0' || (text[i] & 0xC0) != 0x80)
            return 1;
    }
    return length;
}

static void wrap_text(const char *source, char *destination, size_t capacity,
                      unsigned max_columns, unsigned max_lines)
{
    size_t input = 0;
    size_t output = 0;
    unsigned column = 0;
    unsigned line = 1;
    if (capacity == 0)
        return;
    destination[0] = '\0';

    while (source[input] != '\0' && line <= max_lines) {
        if (source[input] == '\r') {
            input++;
            continue;
        }
        if (source[input] == '\n') {
            input++;
            if (line == max_lines)
                break;
            if (output + 1 >= capacity)
                break;
            destination[output++] = '\n';
            destination[output] = '\0';
            line++;
            column = 0;
            continue;
        }
        if (column >= max_columns) {
            if (line == max_lines || output + 1 >= capacity)
                break;
            destination[output++] = '\n';
            destination[output] = '\0';
            line++;
            column = 0;
        }

        const size_t sequence = utf8_sequence_length((const unsigned char *)source + input);
        if (output + sequence >= capacity)
            break;
        for (size_t i = 0; i < sequence; i++)
            destination[output++] = source[input++];
        destination[output] = '\0';
        column++;
    }
}

static void draw_preview(int32_t x, int32_t y, const char *label, const char *text)
{
    const size_t length = strlen(text);
    const char *shown = text;
    if (length > 104) {
        shown = text + length - 104;
        xsdk_text_draw(x, y, 1, COLOR_MUTED, label);
        xsdk_text_draw(x + 90, y, 1, COLOR_TEXT, "...");
        xsdk_text_draw(x + 120, y, 1, COLOR_TEXT, shown);
    } else {
        xsdk_text_draw(x, y, 1, COLOR_MUTED, label);
        xsdk_text_draw(x + 90, y, 1, COLOR_TEXT, shown);
    }
}

static void draw_keyboard(const ChatApp *app)
{
    for (unsigned row = 0; row < KEY_ROWS; row++) {
        for (unsigned column = 0; column < KEY_COLUMNS; column++) {
            const unsigned index = row * KEY_COLUMNS + column;
            const int32_t x = 70 + (int32_t)column * 112;
            const int32_t y = 407 + (int32_t)row * 43;
            const bool selected = index == app->cursor;
            char label[16];
            const char *key = virtual_keys[index];
            if (strcmp(key, "SPACE") == 0)
                copy_text(label, sizeof label, "ESPACO");
            else if (strcmp(key, "SEND") == 0)
                copy_text(label, sizeof label, "ENVIAR");
            else if (strcmp(key, "DEL") == 0)
                copy_text(label, sizeof label, "APAGAR");
            else {
                label[0] = key[0];
                if (app->lowercase && label[0] >= 'A' && label[0] <= 'Z')
                    label[0] = (char)(label[0] - 'A' + 'a');
                label[1] = '\0';
            }
            const uint32_t color = selected ? COLOR_SELECTED : COLOR_TEXT;
            if (selected) {
                xsdk_text_draw(x, y, 1, color, ">[");
                xsdk_text_draw(x + 20, y, 1, color, label);
                xsdk_text_draw(x + 20 + (int32_t)strlen(label) * 10, y, 1, color, "]");
            } else {
                xsdk_text_draw(x + 20, y, 1, color, label);
            }
        }
    }
}

static void draw_ui(const ChatApp *app, uint32_t width, uint32_t height, bool controller_ok)
{
    char wrapped[DISPLAY_REPLY_CAPACITY];
    const unsigned columns = width > 150 ? (width - 120) / 10 : 48;
    const int32_t left = width > 120 ? 28 : 12;
    (void)height;

    xsdk_text_draw(left, 22, 2, COLOR_ACCENT, "ChatGPT - Xbox 360");
    if (!controller_ok)
        xsdk_text_draw(left, 66, 1, COLOR_ERROR, "Controle nao detectado");
    else if (app->configured)
        xsdk_text_draw(left, 66, 1, COLOR_ACCENT, "Configuracao carregada - rede verificada ao enviar");
    else
        xsdk_text_draw(left, 66, 1, COLOR_ERROR, "Sem configuracao - pressione Start para recarregar");

    if (app->has_exchange) {
        draw_preview(left, 104, "Voce:", app->submitted);
        if (app->exchange_ok) {
            xsdk_text_draw(left, 139, 1, COLOR_ACCENT, "Resposta:");
            wrap_text(app->reply, wrapped, sizeof wrapped, columns, 8);
            xsdk_text_draw(left, 163, 1, COLOR_TEXT, wrapped[0] ? wrapped : "(sem texto na resposta)");
        } else {
            wrap_text(app->error, wrapped, sizeof wrapped, columns, 2);
            xsdk_text_draw(left, 139, 1, COLOR_ERROR, wrapped);
        }
    } else if (app->error[0] != '\0') {
        wrap_text(app->error, wrapped, sizeof wrapped, columns, 2);
        xsdk_text_draw(left, 104, 1, COLOR_ERROR, wrapped);
    }

    draw_preview(left, 357, "Entrada:", app->draft);
    draw_keyboard(app);
    xsdk_text_draw(left, 592, 1, COLOR_MUTED,
                   "Setas navegam | A seleciona | B apaga | X envia | Y alterna caixa | Back sai");
    xsdk_text_draw(left, 620, 1, COLOR_MUTED,
                   "O envio e sincronico e pode demorar. Start tenta reconectar quando necessario.");
}

static void move_cursor(ChatApp *app, uint16_t pressed)
{
    unsigned row = app->cursor / KEY_COLUMNS;
    unsigned column = app->cursor % KEY_COLUMNS;
    if (pressed & INPUT_GAMEPAD_DPAD_UP) {
        if (row > 0)
            row--;
    } else if (pressed & INPUT_GAMEPAD_DPAD_DOWN) {
        if (row + 1 < KEY_ROWS)
            row++;
    } else if (pressed & INPUT_GAMEPAD_DPAD_LEFT) {
        if (column > 0)
            column--;
    } else if (pressed & INPUT_GAMEPAD_DPAD_RIGHT) {
        if (column + 1 < KEY_COLUMNS)
            column++;
    }
    app->cursor = row * KEY_COLUMNS + column;
}

static void run(ChatApp *app, uint32_t width, uint32_t height)
{
    uint16_t previous_buttons = 0;
    for (;;) {
        INPUT_STATE input = { 0 };
        const uint32_t input_result = XamInputGetState(0, 0, &input);
        const bool controller_ok = input_result == ERROR_SUCCESS;
        if (!controller_ok)
            input = (INPUT_STATE){ 0 };

        const uint16_t buttons = input.gamepad.buttons;
        const uint16_t pressed = buttons & (uint16_t)~previous_buttons;
        previous_buttons = buttons;
        if (pressed & INPUT_GAMEPAD_BACK)
            break;

        move_cursor(app, pressed);
        if (pressed & INPUT_GAMEPAD_B)
            remove_last_char(app);
        if (pressed & INPUT_GAMEPAD_Y)
            app->lowercase = !app->lowercase;
        if ((pressed & INPUT_GAMEPAD_START) && !app->configured)
            reconnect(app);
        if (pressed & INPUT_GAMEPAD_A)
            activate_key(app);
        if (pressed & INPUT_GAMEPAD_X)
            send_message(app);

        uint32_t address = 0;
        const NTSTATUS begin_status = xsdk_present_begin(&address, BEGIN_TIMEOUT_MS);
        if (!NT_SUCCESS(begin_status))
            break;

        xsdk_gpu_set_target(width, height);
        draw_ui(app, width, height, controller_ok);
        xsdk_gpu_resolve(address, width, height, CLEAR_ARGB);
        xsdk_present_end();
    }
}

int main(void)
{
    ChatApp app;
    memset(&app, 0, sizeof app);
    reconnect(&app);

    NTSTATUS status = xsdk_splash_show(1000);
    (void)status;
    status = xsdk_gpu_open();
    if (!NT_SUCCESS(status))
        return 1;

    status = xsdk_text_open();
    if (!NT_SUCCESS(status)) {
        xsdk_gpu_close();
        return 1;
    }

    uint32_t width = 0;
    uint32_t height = 0;
    status = xsdk_present_open(XSDK_DISPLAY_720P, BUFFERS, SWAP_INTERVAL, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_text_close();
        xsdk_gpu_close();
        return 1;
    }

    run(&app, width, height);
    xsdk_present_close();
    xsdk_text_close();
    status = xsdk_gpu_close();
    return NT_SUCCESS(status) ? 0 : 1;
}
