#ifndef CHAT_GPT_XBOX_CLIENT_H
#define CHAT_GPT_XBOX_CLIENT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Inicializa a configuração e o transporte HTTPS. Não faz requisições de rede. */
int client_init(void);

/* Envia uma mensagem à conversa ativa e copia a resposta em reply. */
int client_send(const char *message, char *reply, size_t reply_capacity);

/* Retorna um erro genérico da última operação; não contém token nem corpo HTTP. */
const char *client_last_error(void);

#ifdef __cplusplus
}
#endif

#endif /* CHAT_GPT_XBOX_CLIENT_H */
