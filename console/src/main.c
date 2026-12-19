#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define MAX_TEXT 512
#define MAX_ITEMS 32

typedef enum { SCREEN_CHAT, SCREEN_PROJECTS, SCREEN_SETTINGS } Screen;
typedef struct { char title[80]; unsigned message_count; } Conversation;
typedef struct { char name[80]; } Project;

typedef struct {
    Screen screen;
    char draft[MAX_TEXT];
    size_t draft_len;
    unsigned keyboard_cursor;
    Conversation chats[MAX_ITEMS];
    Project projects[MAX_ITEMS];
    unsigned chat_count, project_count;
} ChatGPTApp;

static const char *virtual_keys[40] = {
 "1","2","3","4","5","6","7","8","9","0",
 "Q","W","E","R","T","Y","U","I","O","P",
 "A","S","D","F","G","H","J","K","L","-",
 "Z","X","C","V","B","N","M","SPACE","DEL","SEND"
};

static void new_conversation(ChatGPTApp *a) {
    if (a->chat_count >= MAX_ITEMS) return;
    Conversation *c = &a->chats[a->chat_count++];
    memset(c, 0, sizeof(*c));
    strncpy(c->title, "Nova conversa", sizeof(c->title)-1);
    a->screen = SCREEN_CHAT;
}
static void new_project(ChatGPTApp *a, const char *name) {
    if (a->project_count >= MAX_ITEMS) return;
    Project *p = &a->projects[a->project_count++];
    memset(p, 0, sizeof(*p));
    strncpy(p->name, name, sizeof(p->name)-1);
}
static void virtual_key_press(ChatGPTApp *a, const char *key) {
    if (!strcmp(key, "DEL")) {
        if (a->draft_len) a->draft[--a->draft_len] = 0;
    } else if (!strcmp(key, "SPACE")) {
        if (a->draft_len + 1 < sizeof(a->draft)) a->draft[a->draft_len++] = ' ';
    } else if (!strcmp(key, "SEND")) {
        /* TODO: POST draft to backend using verified XSDK HTTPS transport. */
    } else {
        size_t n = strlen(key);
        if (a->draft_len + n < sizeof(a->draft)) {
            memcpy(a->draft + a->draft_len, key, n);
            a->draft_len += n;
            a->draft[a->draft_len] = 0;
        }
    }
}
int main(void) {
    ChatGPTApp app;
    memset(&app, 0, sizeof(app));
    app.screen = SCREEN_CHAT;
    new_conversation(&app);
    new_project(&app, "Meu projeto");
    (void)virtual_keys;
    (void)virtual_key_press;
    /* TODO: initialize GPU, render 720p UI, poll controller and call backend.
       Bind these to APIs from the exact XSDK version used to build this title. */
    return (app.chat_count == 1 && app.project_count == 1) ? 0 : 1;
}
