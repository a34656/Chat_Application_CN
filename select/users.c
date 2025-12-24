typedef struct 
{
    char username[50];
    char password[50];
}User;

User users[100];
int user_count = 0;

void create_user()
{
    if(user_count  >= 100)
    {
        printf("User limit reached.\n");
        return;
    }

    printf("Enter username:");
    scanf("%49s", users[user_count].username);

    printf("Enter password:");
    scanf("%49s", users[user_count].password);

    user_count+;
    printf("User created suceessfully.\n");
}

void list_users()
{
    printf("Registered Users:\n");
    for(int i = 0; i < user_count; i++)
    {
        printf("Username: %s\n", users[i].username);    
    }
}

int main()
{
    int choice;
    while(1)
    {
        printf("1. Create Users\n");
        printf("2. List Users\n");
        printf("3. Exit\n");
        printf("Enter choice:");
        scanf("%d", &choice);
        switch(choice)
        {
            case 1:
                create_user();
                break;
            case 2:
                list_users();
                break;
            case 3:
                exit(0);
            default:
                printf("Invalid choice.\n");
        }
    }
    return 0;
}