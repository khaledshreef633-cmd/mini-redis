#define _CRT_SECURE_NO_WARNINGS

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>
#include <process.h>
#include <stdint.h>

#pragma comment(lib, "Ws2_32.lib")

#define PORT 6380
#define HASH_SIZE 101
#define BUFFER_SIZE 4096
#define MAX_KEY 100
#define MAX_VALUE 500

/* =========================================================
   DATABASE
   ========================================================= */

typedef struct KeyValue
{
    char key[MAX_KEY];
    char value[MAX_VALUE];
    struct KeyValue* next;
} KeyValue;

KeyValue* database[HASH_SIZE] = { 0 };

int database_size = 0;

HANDLE database_mutex;


/* =========================================================
   HASH FUNCTION
   ========================================================= */

unsigned int hash_function(const char* key)
{
    unsigned long hash = 5381;
    int c;

    while ((c = *key++))
    {
        hash = ((hash << 5) + hash) + c;
    }

    return (unsigned int)(hash % HASH_SIZE);
}


/* =========================================================
   FIND KEY
   ========================================================= */

KeyValue* find_key(const char* key)
{
    unsigned int index = hash_function(key);

    KeyValue* current = database[index];

    while (current != NULL)
    {
        if (strcmp(current->key, key) == 0)
        {
            return current;
        }

        current = current->next;
    }

    return NULL;
}


/* =========================================================
   SET
   ========================================================= */

void set_value(const char* key, const char* value)
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    KeyValue* existing =
        find_key(key);

    if (existing != NULL)
    {
        strcpy_s(
            existing->value,
            MAX_VALUE,
            value
        );

        ReleaseMutex(
            database_mutex
        );

        return;
    }

    KeyValue* new_item =
        (KeyValue*)malloc(
            sizeof(KeyValue)
        );

    if (new_item == NULL)
    {
        ReleaseMutex(
            database_mutex
        );

        return;
    }

    strcpy_s(
        new_item->key,
        MAX_KEY,
        key
    );

    strcpy_s(
        new_item->value,
        MAX_VALUE,
        value
    );

    unsigned int index =
        hash_function(key);

    new_item->next =
        database[index];

    database[index] =
        new_item;

    database_size++;

    ReleaseMutex(
        database_mutex
    );
}


/* =========================================================
   GET
   ========================================================= */

void get_value(
    const char* key,
    char* response,
    int response_size
)
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    KeyValue* item =
        find_key(key);

    if (item == NULL)
    {
        strcpy_s(
            response,
            response_size,
            "(nil)"
        );
    }
    else
    {
        strcpy_s(
            response,
            response_size,
            item->value
        );
    }

    ReleaseMutex(
        database_mutex
    );
}


/* =========================================================
   DELETE
   ========================================================= */

int delete_value(const char* key)
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    unsigned int index =
        hash_function(key);

    KeyValue* current =
        database[index];

    KeyValue* previous = NULL;

    while (current != NULL)
    {
        if (strcmp(
            current->key,
            key
        ) == 0)
        {
            if (previous == NULL)
            {
                database[index] =
                    current->next;
            }
            else
            {
                previous->next =
                    current->next;
            }

            free(current);

            database_size--;

            ReleaseMutex(
                database_mutex
            );

            return 1;
        }

        previous = current;

        current =
            current->next;
    }

    ReleaseMutex(
        database_mutex
    );

    return 0;
}


/* =========================================================
   EXISTS
   ========================================================= */

int exists_key(const char* key)
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    KeyValue* item =
        find_key(key);

    int result =
        (item != NULL);

    ReleaseMutex(
        database_mutex
    );

    return result;
}


/* =========================================================
   COUNT
   ========================================================= */

int get_count()
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    int count =
        database_size;

    ReleaseMutex(
        database_mutex
    );

    return count;
}


/* =========================================================
   KEYS
   ========================================================= */

void get_keys(
    char* response,
    int response_size
)
{
    WaitForSingleObject(
        database_mutex,
        INFINITE
    );

    response[0] = '\0';

    for (int i = 0;
        i < HASH_SIZE;
        i++)
    {
        KeyValue* current =
            database[i];

        while (current != NULL)
        {
            if (strlen(response) +
                strlen(current->key) + 2
                < response_size)
            {
                strcat_s(
                    response,
                    response_size,
                    current->key
                );

                strcat_s(
                    response,
                    response_size,
                    "\n"
                );
            }

            current =
                current->next;
        }
    }

    if (response[0] == '\0')
    {
        strcpy_s(
            response,
            response_size,
            "(empty)\n"
        );
    }

    ReleaseMutex(
        database_mutex
    );
}


/* =========================================================
   HELP
   ========================================================= */

void get_help(
    char* response,
    int response_size
)
{
    strcpy_s(
        response,
        response_size,
        "Available commands:\n"
        "SET key value\n"
        "GET key\n"
        "DEL key\n"
        "EXISTS key\n"
        "KEYS\n"
        "COUNT\n"
        "PING\n"
        "HELP\n"
        "QUIT"
    );
}


/* =========================================================
   SEND ALL
   ========================================================= */

int send_all(
    SOCKET socket,
    const char* data,
    int length
)
{
    int total = 0;

    while (total < length)
    {
        int sent =
            send(
                socket,
                data + total,
                length - total,
                0
            );

        if (sent == SOCKET_ERROR)
        {
            return 0;
        }

        total += sent;
    }

    return 1;
}


/* =========================================================
   RECEIVE LINE
   ========================================================= */

int receive_line(
    SOCKET socket,
    char* buffer,
    int size
)
{
    int position = 0;

    while (position < size - 1)
    {
        char c;

        int received =
            recv(
                socket,
                &c,
                1,
                0
            );

        if (received <= 0)
        {
            return 0;
        }

        if (c == '\n')
        {
            break;
        }

        if (c != '\r')
        {
            buffer[position++] =
                c;
        }
    }

    buffer[position] = '\0';

    return 1;
}


/* =========================================================
   RECEIVE RESPONSE
   ========================================================= */

int receive_response(
    SOCKET socket,
    char* buffer,
    int size
)
{
    int position = 0;

    while (position < size - 1)
    {
        char c;

        int received =
            recv(
                socket,
                &c,
                1,
                0
            );

        if (received <= 0)
        {
            return 0;
        }

        buffer[position++] = c;

        /*
           Response ends with:
           \nEND\n
        */

        if (position >= 5)
        {
            if (buffer[position - 5] == '\n' &&
                buffer[position - 4] == 'E' &&
                buffer[position - 3] == 'N' &&
                buffer[position - 2] == 'D' &&
                buffer[position - 1] == '\n')
            {
                buffer[position - 5] =
                    '\0';

                return 1;
            }
        }
    }

    buffer[position] = '\0';

    return 1;
}


/* =========================================================
   PROCESS COMMAND
   ========================================================= */

void process_command(
    char* command,
    char* response,
    int response_size
)
{
    char operation[50] = "";
    char key[MAX_KEY] = "";
    char value[MAX_VALUE] = "";

    int parts =
        sscanf_s(
            command,
            "%49s %99s %499[^\n]",
            operation,
            (unsigned)_countof(operation),
            key,
            (unsigned)_countof(key),
            value,
            (unsigned)_countof(value)
        );


    /* PING */

    if (_stricmp(
        operation,
        "PING"
    ) == 0)
    {
        strcpy_s(
            response,
            response_size,
            "PONG"
        );
    }


    /* SET */

    else if (_stricmp(
        operation,
        "SET"
    ) == 0)
    {
        if (parts < 3)
        {
            strcpy_s(
                response,
                response_size,
                "ERROR: Usage SET key value"
            );

            return;
        }

        set_value(
            key,
            value
        );

        strcpy_s(
            response,
            response_size,
            "OK"
        );
    }


    /* GET */

    else if (_stricmp(
        operation,
        "GET"
    ) == 0)
    {
        if (parts < 2)
        {
            strcpy_s(
                response,
                response_size,
                "ERROR: Usage GET key"
            );

            return;
        }

        get_value(
            key,
            response,
            response_size
        );
    }


    /* DEL */

    else if (_stricmp(
        operation,
        "DEL"
    ) == 0)
    {
        if (parts < 2)
        {
            strcpy_s(
                response,
                response_size,
                "ERROR: Usage DEL key"
            );

            return;
        }

        if (delete_value(key))
        {
            strcpy_s(
                response,
                response_size,
                "1"
            );
        }
        else
        {
            strcpy_s(
                response,
                response_size,
                "0"
            );
        }
    }


    /* EXISTS */

    else if (_stricmp(
        operation,
        "EXISTS"
    ) == 0)
    {
        if (parts < 2)
        {
            strcpy_s(
                response,
                response_size,
                "ERROR: Usage EXISTS key"
            );

            return;
        }

        if (exists_key(key))
        {
            strcpy_s(
                response,
                response_size,
                "1"
            );
        }
        else
        {
            strcpy_s(
                response,
                response_size,
                "0"
            );
        }
    }


    /* COUNT */

    else if (_stricmp(
        operation,
        "COUNT"
    ) == 0)
    {
        sprintf_s(
            response,
            response_size,
            "%d",
            get_count()
        );
    }


    /* KEYS */

    else if (_stricmp(
        operation,
        "KEYS"
    ) == 0)
    {
        get_keys(
            response,
            response_size
        );
    }


    /* HELP */

    else if (_stricmp(
        operation,
        "HELP"
    ) == 0)
    {
        get_help(
            response,
            response_size
        );
    }


    /* QUIT */

    else if (_stricmp(
        operation,
        "QUIT"
    ) == 0)
    {
        strcpy_s(
            response,
            response_size,
            "BYE"
        );
    }


    /* UNKNOWN */

    else
    {
        strcpy_s(
            response,
            response_size,
            "ERROR: Unknown command"
        );
    }
}


/* =========================================================
   CLIENT THREAD
   ========================================================= */

unsigned __stdcall client_thread(
    void* argument
)
{
    SOCKET client_socket =
        (SOCKET)(uintptr_t)argument;

    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE];
    char final_response[BUFFER_SIZE + 20];


    printf(
        "\nNew client connected.\n"
    );


    /*
       Welcome message.
    */

    send_all(
        client_socket,
        "Welcome to Mini-Redis!\nEND\n",
        (int)strlen(
            "Welcome to Mini-Redis!\nEND\n"
        )
    );


    while (1)
    {
        memset(
            buffer,
            0,
            sizeof(buffer)
        );

        memset(
            response,
            0,
            sizeof(response)
        );


        if (!receive_line(
            client_socket,
            buffer,
            sizeof(buffer)))
        {
            break;
        }


        printf(
            "Command: %s\n",
            buffer
        );


        process_command(
            buffer,
            response,
            sizeof(response)
        );


        /*
           Add END marker.
        */

        sprintf_s(
            final_response,
            sizeof(final_response),
            "%s\nEND\n",
            response
        );


        if (!send_all(
            client_socket,
            final_response,
            (int)strlen(
                final_response
            )
        ))
        {
            break;
        }


        if (_stricmp(
            buffer,
            "QUIT"
        ) == 0)
        {
            break;
        }
    }


    closesocket(
        client_socket
    );


    printf(
        "Client disconnected.\n"
    );


    return 0;
}


/* =========================================================
   SERVER
   ========================================================= */

void run_server()
{
    WSADATA wsa_data;


    if (WSAStartup(
        MAKEWORD(2, 2),
        &wsa_data
    ) != 0)
    {
        printf(
            "WSAStartup failed.\n"
        );

        return;
    }


    database_mutex =
        CreateMutex(
            NULL,
            FALSE,
            NULL
        );


    SOCKET server_socket =
        socket(
            AF_INET,
            SOCK_STREAM,
            0
        );


    if (server_socket ==
        INVALID_SOCKET)
    {
        printf(
            "Socket creation failed.\n"
        );

        WSACleanup();

        return;
    }


    int option = 1;


    setsockopt(
        server_socket,
        SOL_SOCKET,
        SO_REUSEADDR,
        (char*)&option,
        sizeof(option)
    );


    struct sockaddr_in server_address;


    memset(
        &server_address,
        0,
        sizeof(server_address)
    );


    server_address.sin_family =
        AF_INET;


    server_address.sin_addr.s_addr =
        htonl(INADDR_ANY);


    server_address.sin_port =
        htons(PORT);


    if (bind(
        server_socket,
        (struct sockaddr*)&server_address,
        sizeof(server_address)
    ) == SOCKET_ERROR)
    {
        printf(
            "\nBind failed.\n"
        );

        closesocket(
            server_socket
        );

        CloseHandle(
            database_mutex
        );

        WSACleanup();

        return;
    }


    if (listen(
        server_socket,
        SOMAXCONN
    ) == SOCKET_ERROR)
    {
        printf(
            "Listen failed.\n"
        );

        closesocket(
            server_socket
        );

        CloseHandle(
            database_mutex
        );

        WSACleanup();

        return;
    }


    printf(
        "\n=================================\n"
    );

    printf(
        "       MINI-REDIS SERVER\n"
    );

    printf(
        "=================================\n"
    );

    printf(
        "Server started successfully.\n"
    );

    printf(
        "Port: %d\n",
        PORT
    );

    printf(
        "Waiting for clients...\n"
    );

    printf(
        "=================================\n"
    );


    while (1)
    {
        struct sockaddr_in client_address;

        int client_size =
            sizeof(client_address);


        SOCKET client_socket =
            accept(
                server_socket,
                (struct sockaddr*)&client_address,
                &client_size
            );


        if (client_socket ==
            INVALID_SOCKET)
        {
            printf(
                "Accept failed.\n"
            );

            continue;
        }


        uintptr_t thread =
            _beginthreadex(
                NULL,
                0,
                client_thread,
                (void*)(uintptr_t)client_socket,
                0,
                NULL
            );


        if (thread == 0)
        {
            printf(
                "Could not create client thread.\n"
            );

            closesocket(
                client_socket
            );
        }
        else
        {
            CloseHandle(
                (HANDLE)thread
            );
        }
    }
}


/* =========================================================
   CLIENT
   ========================================================= */

void run_client()
{
    WSADATA wsa_data;


    if (WSAStartup(
        MAKEWORD(2, 2),
        &wsa_data
    ) != 0)
    {
        printf(
            "WSAStartup failed.\n"
        );

        return;
    }


    SOCKET client_socket =
        socket(
            AF_INET,
            SOCK_STREAM,
            0
        );


    if (client_socket ==
        INVALID_SOCKET)
    {
        printf(
            "Socket creation failed.\n"
        );

        WSACleanup();

        return;
    }


    struct sockaddr_in server_address;


    memset(
        &server_address,
        0,
        sizeof(server_address)
    );


    server_address.sin_family =
        AF_INET;


    /*
       Use inet_pton.
    */

    if (inet_pton(
        AF_INET,
        "127.0.0.1",
        &server_address.sin_addr
    ) != 1)
    {
        printf(
            "Invalid server address.\n"
        );

        closesocket(
            client_socket
        );

        WSACleanup();

        return;
    }


    server_address.sin_port =
        htons(6380);


    printf(
        "\nConnecting to Mini-Redis server...\n"
    );


    if (connect(
        client_socket,
        (struct sockaddr*)&server_address,
        sizeof(server_address)
    ) == SOCKET_ERROR)
    {
        printf(
            "\nERROR: Could not connect to server.\n"
        );

        printf(
            "Make sure the Server is running first.\n"
        );

        closesocket(
            client_socket
        );

        WSACleanup();

        return;
    }


    printf(
        "Connected successfully!\n"
    );


    /*
       Receive welcome message completely.
    */

    char welcome[BUFFER_SIZE];


    if (!receive_response(
        client_socket,
        welcome,
        sizeof(welcome)
    ))
    {
        printf(
            "Could not receive welcome message.\n"
        );

        closesocket(
            client_socket
        );

        WSACleanup();

        return;
    }


    printf(
        "%s\n",
        welcome
    );


    printf(
        "Type HELP to see commands.\n"
    );


    char buffer[BUFFER_SIZE];
    char response[BUFFER_SIZE];


    while (1)
    {
        printf(
            "\n> "
        );


        if (fgets(
            buffer,
            sizeof(buffer),
            stdin
        ) == NULL)
        {
            break;
        }


        buffer[strcspn(
            buffer,
            "\r\n"
        )] = '\0';


        if (strlen(buffer) == 0)
        {
            continue;
        }


        char send_buffer[BUFFER_SIZE];


        sprintf_s(
            send_buffer,
            sizeof(send_buffer),
            "%s\n",
            buffer
        );


        if (!send_all(
            client_socket,
            send_buffer,
            (int)strlen(
                send_buffer
            )
        ))
        {
            printf(
                "Connection lost.\n"
            );

            break;
        }


        memset(
            response,
            0,
            sizeof(response)
        );


        if (!receive_response(
            client_socket,
            response,
            sizeof(response)
        ))
        {
            printf(
                "Connection lost.\n"
            );

            break;
        }


        printf(
            "%s\n",
            response
        );


        if (_stricmp(
            buffer,
            "QUIT"
        ) == 0)
        {
            break;
        }
    }


    closesocket(
        client_socket
    );


    WSACleanup();


    printf(
        "\nClient stopped.\n"
    );
}


/* =========================================================
   MAIN
   ========================================================= */

int main()
{
    printf(
        "\n============================================\n"
    );

    printf(
        "          KHALED SHREEF PROJECT\n"
    );

    printf(
        "              MINI-REDIS\n"
    );

    printf(
        "============================================\n"
    );


    printf(
        "\n1. Start Server\n"
    );

    printf(
        "2. Start Client\n"
    );


    printf(
        "\nChoose: "
    );


    int choice;


    scanf_s(
        "%d",
        &choice
    );


    getchar();


    if (choice == 1)
    {
        run_server();
    }
    else if (choice == 2)
    {
        run_client();
    }
    else
    {
        printf(
            "Invalid choice.\n"
        );
    }


    return 0;
}
