#ifndef CHAT_DB_H
#define CHAT_DB_H

#include <sqlite3.h>
#include <pthread.h>

// -------------------- Data Structures --------------------
typedef struct {
    int id;
    char username[50];
    char password[50];
} User;

extern sqlite3 *db;
extern pthread_mutex_t db_mutex;
extern User logged_in_user;
extern int is_logged_in;

int init_db(const char *db_name);
void close_db();

int create_user(const char *username, const char *password);
void list_users();
int login_user(const char *username, const char *password);

int send_message(const char *from_username, const char *message);
int save_message_to_db(const char *from_username, const char *message);

void list_messages_for_user(const char *username);

// Add private messaging function
int send_private_message(const char *from_username, const char *to_username, const char *message);

// Remove conflicting declaration - we'll use the simplified version in server2.c
// void get_online_users(char ***usernames, int *count);

// Remove this - not implemented
// int start_http_bridge(unsigned short port);

#endif