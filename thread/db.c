#include "sql.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

sqlite3 *db = NULL;
pthread_mutex_t db_mutex = PTHREAD_MUTEX_INITIALIZER;
User logged_in_user;
int is_logged_in = 0;

int init_db(const char *db_name) 
{
    char *err_msg = 0;
    int rc = sqlite3_open(db_name, &db);

    if (rc != SQLITE_OK) {
        fprintf(stderr, "❌ Cannot open DB: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    const char *sql_users =
        "CREATE TABLE IF NOT EXISTS users("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "username TEXT NOT NULL UNIQUE,"
        "password TEXT NOT NULL);";

    rc = sqlite3_exec(db, sql_users, 0, 0, &err_msg);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "❌ SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    const char *sql_msgs =
        "CREATE TABLE IF NOT EXISTS messages("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "sender_id INTEGER,"
        "receiver_id INTEGER,"  // NULL for group messages, user_id for private
        "message TEXT,"
        "message_type INTEGER DEFAULT 0,"  // 0 = group, 1 = private
        "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,"
        "FOREIGN KEY(sender_id) REFERENCES users(id),"
        "FOREIGN KEY(receiver_id) REFERENCES users(id));";

    rc = sqlite3_exec(db, sql_msgs, 0, 0, &err_msg);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "❌ SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        return -1;
    }

    return 0;
}

void close_db() {
    if (db) sqlite3_close(db);
}

int create_user(const char *username, const char *password) 
{
    pthread_mutex_lock(&db_mutex);

    const char *sql = "INSERT INTO users(username, password) VALUES (?, ?);";
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "❌ Insert failed: %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    printf("✅ User created: %s\n", username);
    return 0;
}

void list_users() 
{
    const char *sql = "SELECT id, username FROM users;";
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        return;
    }

    printf("\n📋 Registered Users:\n");
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int id = sqlite3_column_int(stmt, 0);
        const unsigned char *username = sqlite3_column_text(stmt, 1);
        printf("%d. %s\n", id, username);
    }

    sqlite3_finalize(stmt);
}



int login_user(const char *username, const char *password) {
    const char *sql = "SELECT id, username, password FROM users WHERE username = ? AND password = ?;";
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    int result = -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        logged_in_user.id = sqlite3_column_int(stmt, 0);
        strcpy(logged_in_user.username, (const char *)sqlite3_column_text(stmt, 1));
        strcpy(logged_in_user.password, (const char *)sqlite3_column_text(stmt, 2));
        is_logged_in = 1;
        printf("✅ Login successful! Welcome, %s\n", logged_in_user.username);
        result = 0;
    } else {
        printf("❌ Login failed: Invalid credentials\n");
    }

    sqlite3_finalize(stmt);
    return result;
}

// -------------------- Messaging Functions --------------------
int send_message(const char *from_username, const char *message) {
    pthread_mutex_lock(&db_mutex);

    sqlite3_stmt *stmt;
    int sender_id = -1;

    // Get sender_id
    const char *sql_get_id = "SELECT id FROM users WHERE username=?;";
    if (sqlite3_prepare_v2(db, sql_get_id, -1, &stmt, 0) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, from_username, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW)
            sender_id = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }

    if (sender_id == -1) {
        fprintf(stderr, "❌ Invalid sender: %s\n", from_username);
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    // Insert message with NULL receiver_id for broadcast
    const char *sql_insert = "INSERT INTO messages(sender_id, message) VALUES (?, ?);";
    if (sqlite3_prepare_v2(db, sql_insert, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, sender_id);
    sqlite3_bind_text(stmt, 2, message, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "❌ Message insert failed: %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    printf("📨 %s: %s\n", from_username, message);
    return 0;
}
// In db.c
int save_message_to_db(const char *from_username, const char *message) {
    return send_message(from_username, message);  // just call your existing function
}


void list_messages_for_user(const char *username) {
    const char *sql =
        "SELECT u1.username, m.message, m.timestamp "
        "FROM messages m "
        "JOIN users u1 ON m.sender_id = u1.id "
        "JOIN users u2 ON m.receiver_id = u2.id "
        "WHERE u2.username = ? ORDER BY m.timestamp;";

    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        return;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);

    printf("\n📩 Messages for %s:\n", username);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char *from = (const char *)sqlite3_column_text(stmt, 0);
        const char *msg = (const char *)sqlite3_column_text(stmt, 1);
        const char *time = (const char *)sqlite3_column_text(stmt, 2);
        printf("[%s] %s: %s\n", time, from, msg);
    }

    sqlite3_finalize(stmt);
}

// Add to db.c
int send_private_message(const char *from_username, const char *to_username, const char *message) {
    pthread_mutex_lock(&db_mutex);

    sqlite3_stmt *stmt;
    int sender_id = -1;
    int receiver_id = -1;

    // Get sender_id
    const char *sql_get_id = "SELECT id FROM users WHERE username=?;";
    if (sqlite3_prepare_v2(db, sql_get_id, -1, &stmt, 0) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, from_username, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW)
            sender_id = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }

    // Get receiver_id
    if (sqlite3_prepare_v2(db, sql_get_id, -1, &stmt, 0) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, to_username, -1, SQLITE_STATIC);
        if (sqlite3_step(stmt) == SQLITE_ROW)
            receiver_id = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }

    if (sender_id == -1 || receiver_id == -1) {
        fprintf(stderr, "❌ Invalid sender or receiver\n");
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    // Insert private message
    const char *sql_insert = "INSERT INTO messages(sender_id, receiver_id, message, message_type) VALUES (?, ?, ?, 1);";
    if (sqlite3_prepare_v2(db, sql_insert, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "❌ Prepare failed: %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_bind_int(stmt, 1, sender_id);
    sqlite3_bind_int(stmt, 2, receiver_id);
    sqlite3_bind_text(stmt, 3, message, -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "❌ Private message insert failed: %s\n", sqlite3_errmsg(db));
        sqlite3_finalize(stmt);
        pthread_mutex_unlock(&db_mutex);
        return -1;
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);

    printf("📨 PRIVATE %s -> %s: %s\n", from_username, to_username, message);
    return 0;
}

// Function to get online users
// void get_online_users(char ***usernames, int *count) {
//     pthread_mutex_lock(&db_mutex);
    
//     const char *sql = "SELECT username FROM users WHERE id IN ("
//                       "SELECT DISTINCT user_id FROM sessions WHERE is_online=1);";
//     sqlite3_stmt *stmt;
    
//     *count = 0;
//     *usernames = NULL;
    
//     if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
//         pthread_mutex_unlock(&db_mutex);
//         return -1;
//     }
    
//     // First pass: count results
//     while (sqlite3_step(stmt) == SQLITE_ROW) {
//         (*count)++;
//     }
//     sqlite3_finalize(stmt);
    
//     if (*count == 0) {
//         pthread_mutex_unlock(&db_mutex);
//         return 0;
//     }
    
//     // Allocate memory
//     *usernames = malloc(*count * sizeof(char*));
    
//     // Second pass: get data
//     if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
//         free(*usernames);
//         pthread_mutex_unlock(&db_mutex);
//         return -1;
//     }
    
//     int i = 0;
//     while (sqlite3_step(stmt) == SQLITE_ROW && i < *count) {
//         const char *username = (const char*)sqlite3_column_text(stmt, 0);
//         (*usernames)[i] = strdup(username);
//         i++;
//     }
    
//     sqlite3_finalize(stmt);
//     pthread_mutex_unlock(&db_mutex);
//     return 0;
// }