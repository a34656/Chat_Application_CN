#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h> //SQLite's C API header
#include <pthread.h>
extern pthread_mutex_t db_mutex;


typedef struct {
    int id;
    char username[50];
    char password[50];
} User;

sqlite3 *db;//Database connection handle.
User logged_in_user;
int is_logged_in = 0;

void init_db()
{
    char *err_msg = 0;
    int rc = sqlite3_open("chat_users.db", &db);//Opens or creates chat.db

    if(rc != SQLITE_OK)//Check if the database opened successfully
    {
        fprintf(stderr, "Connect open DB: %s\n", sqlite3_errmsg(db));
        exit(1);
    }

    const char *sql = "CREATE TABLE IF NOT EXISTS users("
                      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                      "username TEXT NOT NULL UNIQUE,"
                      "password TEXT NOT NULL);";
//id INTEGER PRIMARY KEY AUTOINCREMENT → Auto-increment user IDs.
//username TEXT UNIQUE → Each username must be unique.
//password TEXT → Store password (plaintext here, but should be hashed in real applications).

    rc = sqlite3_exec(db, sql, 0, 0, &err_msg);
    if(rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        sqlite3_close(db);
        exit(1);
    }
    //FOr messages, new table can be created.
    const char *sql_msg = "CREATE TABLE IF NOT EXISTS messages("
                      "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                      "sender_id INTEGER,"
                      "receiver_id INTEGER,"
                      "message TEXT,"
                      "timestamp DATETIME DEFAULT CURRENT_TIMESTAMP,"
                      "FOREIGN KEY(sender_id) REFERENCES users(id),"
                      "FOREIGN KEY(receiver_id) REFERENCES users(id));";

    rc = sqlite3_exec(db, sql_msg, 0, 0, &err_msg);

    //db: This is a pointer to an open SQLite database connection, obtained using sqlite3_open() or sqlite3_open_v2().
    //sql: This is a null-terminated string containing the SQL statement(s) to be executed. Multiple statements can be separated by semicolons.
    //callback: This is a pointer to a callback function that will be invoked for each row of data returned by a SELECT statement. If no data is expected (e.g., for INSERT, UPDATE, DELETE, or CREATE TABLE statements), or if you don'
    
    if(rc != SQLITE_OK)
    {
        fprintf(stderr, "SQL error: %s\n", err_msg);
        sqlite3_free(err_msg);
        sqlite3_close(db);
        exit(1);
    }
}

int create_user(const char *username, const char *password)
{
    // User u;
    // printf("Enter username:");
    // scanf("%49s", u.username);  
    // printf("Enter password:");
    // scanf("%49s", u.password);

    pthread_mutex_lock(&db_mutex);
    sqlite3_stmt *stmt;
    const char *sql = "INSERT INTO users(username, password) VALUES (?, ?);";
    //sqlite3_stmt *stmt; → compiled statement object.
    //SQL query has placeholders ? instead of directly inserting values. This avoids SQL injection.
    if(sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK)
    {
        printf("Prepare Failed: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    //sqlite3_prepare_v2 compiles the SQL into a prepared statement.
    //-1 → SQLite figures out SQL string length automatically.
    //&stmt → pointer to store compiled query.

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_STATIC);

    //Binds actual values to placeholders ?.
    //1 means first parameter → username.
    //2 means second parameter → password
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        printf("Insert failed: %s\n", sqlite3_errmsg(db));
        return -1;
    } else {
        printf("User created successfully!\n");
        return 0;
    }

    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
    //Executes the statement.
    //sqlite3_step(stmt) runs the INSERT.
    //If return != SQLITE_DONE, insertion failed (e.g., duplicate username).
}

void list_users() {
    const char *sql = "SELECT id, username FROM users;";
    sqlite3_stmt *stmt;

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        printf("Prepare failed: %s\n", sqlite3_errmsg(db));
        return;
    }

    printf("\nRegistered Users:\n");
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        int id = sqlite3_column_int(stmt, 0);
        const unsigned char *username = sqlite3_column_text(stmt, 1);
        printf("%d. %s\n", id, username);
    }

    sqlite3_finalize(stmt);
}

int login_user(const char *username, const char *password)
{
    const char *sql =
        "SELECT id, username, password FROM users WHERE username = ? AND password = ?;";
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        printf("Prepare failed: %s\n", sqlite3_errmsg(db));
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, password, -1, SQLITE_TRANSIENT);

    int result = -1; // default = failure

    if (sqlite3_step(stmt) == SQLITE_ROW) {
        logged_in_user.id = sqlite3_column_int(stmt, 0);
        strcpy(logged_in_user.username, (const char *)sqlite3_column_text(stmt, 1));
        strcpy(logged_in_user.password, (const char *)sqlite3_column_text(stmt, 2));
        is_logged_in = 1;
        printf("Login successful! User ID: %d\n", logged_in_user.id);
        result = 0; // success
    } else {
        printf("Login failed: Invalid username or password.\n");
        result = -1;
    }

    sqlite3_finalize(stmt); // always finalize before returning
    return result;
}


void save_message_to_db(const char *from_username, const char *message)
{

    // if(!is_logged_in)
    // {
    //     printf("You must be looged in to send messages.\n");
    //     return;
    // }
    // // Placeholder function to demonstrate message sending logic.
    // // In a real application, this would involve more complex logic and possibly another database table.
    // sqlite3_stmt *stmt_get;
    // const char *sql_get = "SELECT id FROM users WHERE username = ?;";
    // int receiver_id = -1;
    // if (sqlite3_prepare_v2(db, sql_get, -1, &stmt_get, 0) == SQLITE_OK) {
    //     sqlite3_bind_text(stmt_get, 1, to_username, -1, SQLITE_STATIC);

    //     if (sqlite3_step(stmt_get) == SQLITE_ROW) {
    //         receiver_id = sqlite3_column_int(stmt_get, 0);
    //     }
    //     sqlite3_finalize(stmt_get);
    // }

    // if (receiver_id == -1) {
    //     printf("❌ Receiver not found!\n");
    //     return;
    // }

    // const char *sql_msg = "INSERT INTO messages(sender_id, message) VALUES (?, );";
    // sqlite3_stmt *stmt;

    // if (sqlite3_prepare_v2(db, sql_msg, -1, &stmt, 0) != SQLITE_OK) {
    //     printf("Prepare Failed: %s\n", sqlite3_errmsg(db));
    //     return;
    // }

    // sqlite3_bind_int(stmt, 1, );
    // sqlite3_bind_text(stmt, 2, message, -1, SQLITE_STATIC);

    // if (sqlite3_step(stmt) != SQLITE_DONE) {
    //     printf("❌ Message insert failed: %s\n", sqlite3_errmsg(db));
    // } else {
    //     printf("📨 Message sent to %s: %s\n", to_username, message);
    // }

    // sqlite3_finalize(stmt);
    sqlite3_stmt *stmt;
    const char *sql = "INSERT INTO messages(sender_id, message) "
                      "SELECT id, ? FROM users WHERE username=?;";

    pthread_mutex_lock(&db_mutex);

    if (sqlite3_prepare_v2(db, sql, -1, &stmt, 0) != SQLITE_OK) {
        fprintf(stderr, "Prepare failed (save_message): %s\n", sqlite3_errmsg(db));
        pthread_mutex_unlock(&db_mutex);
        return;
    }

    sqlite3_bind_text(stmt, 1, message, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, from_username, -1, SQLITE_TRANSIENT);

    if (sqlite3_step(stmt) != SQLITE_DONE) {
        fprintf(stderr, "Message insert failed: %s\n", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    pthread_mutex_unlock(&db_mutex);
}

// int main() 
// {
//     int choice;
//     init_db();

//     while (1) {
//         printf("\n1. Create User\n2. List Users\n3. Login\n4. Send Message\n5. Exit\nChoice: ");
//         scanf("%d", &choice);

//         if (choice == 1) create_user();
//         else if (choice == 2) list_users();
//         else if (choice == 3) {
//             char username[50], password[50];
//             printf("Enter username: ");
//             scanf("%49s", username);
//             printf("Enter password: ");
//             scanf("%49s", password);
//             login_user(username, password);
//         }
//         else if (choice == 4) {
//             if (!is_logged_in) {
//                 printf("❌ Please login first!\n");
//                 continue;
//             }
//             char to_username[50], message[256];
//             printf("Enter recipient username: ");
//             scanf("%49s", to_username);
//             getchar(); // consume newline
//             printf("Enter message: ");
//             fgets(message, sizeof(message), stdin);
//             message[strcspn(message, "\n")] = 0; // remove newline
//             send_message(to_username, message);
//         }
//         else if (choice == 5) break;
//         else printf("Invalid choice!\n");
//     }

//     sqlite3_close(db);
//     return 0;
// }