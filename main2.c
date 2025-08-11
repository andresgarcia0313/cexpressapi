#include <arpa/inet.h> // arpa/inet.h se usara para funciones de red como socket, bind, listen, accept que son esenciales para crear un servidor HTTP simple
#include <stdio.h> // stdio.h se usara para imprimir mensajes
#include <stdlib.h> // stdlib.h se usara para funciones de manejo de memoria y salida
#include <string.h> // string.h se usara para manejar cadenas, como copiar y comparar rutas
#include <unistd.h> // unistd.h se usara para funciones POSIX como read y write, que son necesarias para leer peticiones y enviar respuestas a los clientes

typedef struct { // Estructura para definir una ruta en la aplicación
    char path[100]; // Ruta que maneja la petición como "/"
    void (*handler)(int client_fd); // Puntero a la función que maneja la petición, recibe el descriptor de archivo del cliente
} Route; // Estructura que representa una ruta en la aplicación

typedef struct { // Estructura que representa la aplicación
    Route routes[10]; // Arreglo de rutas, aquí se almacenan las rutas y sus manejadores
    int route_count; // Contador de rutas, para saber cuántas rutas se han registrado
} App; // Estructura que representa la aplicación, contiene las rutas y sus manejadores

App express() // Función que inicializa la aplicación
{
    App app; // Creamos una instancia de la aplicación
    app.route_count = 0; // Inicializamos el contador de rutas a 0
    return app; // Retornamos la aplicación inicializada
}

void app_get(App* app, const char* path, void (*handler)(int)) // Función para registrar una ruta GET en la aplicación
{
    strcpy(app->routes[app->route_count].path, path); // Copiamos la ruta al arreglo de rutas
    app->routes[app->route_count].handler = handler; // Asignamos el manejador de la ruta
    app->route_count++; // Incrementamos el contador de rutas
}

void handle_request(App* app, int client_fd, const char* request) // Función que maneja las peticiones entrantes
{
    char method[10], path[100]; // Variables para almacenar el método HTTP y la ruta
    sscanf(request, "%s %s", method, path); // Leemos el método y la ruta de la petición

    for (int i = 0; i < app->route_count; i++) { // Iteramos sobre las rutas registradas
        if (strcmp(method, "GET") == 0 && strcmp(path, app->routes[i].path) == 0) { // Si el método es GET y la ruta coincide con una ruta registrada
            app->routes[i].handler(client_fd); // Llamamos al manejador de la ruta, pasando el descriptor de archivo del cliente
            return; // Salimos de la función después de manejar la petición
        } // Si no se encuentra una ruta que coincida, no hacemos nada
    } // Si no se encuentra una ruta que coincida, enviamos una respuesta 404 Not Found

    const char* not_found = "HTTP/1.1 404 Not Found\r\n" // Respuesta 404 Not Found
                            "Content-Type: text/plain\r\n" // Tipo de contenido de la respuesta
                            "Content-Length: 9\r\n" // Longitud del contenido de la respuesta
                            "\r\n" // Línea en blanco que indica el final de los encabezados
                            "No found"; // Mensaje de error
    write(client_fd, not_found, strlen(not_found)); // Enviamos la respuesta al cliente
}

void app_listen(App* app, int port, void (*onStart)()) // Función para iniciar el servidor y escuchar peticiones
{ 
    int server_fd, new_socket; // Descriptores de archivo para el servidor y el nuevo socket
    struct sockaddr_in address; // Estructura para almacenar la dirección del servidor
    int addrlen = sizeof(address); // Longitud de la dirección
    char buffer[1024] = { 0 }; // Buffer para almacenar la petición entrante

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) { // Creamos el socket
        perror("Error creando el socket"); // Si hay un error al crear el socket, mostramos un mensaje de error y salimos
        exit(EXIT_FAILURE); // Terminamos el programa con un error
    }

    address.sin_family = AF_INET; // Establecemos la familia de direcciones a IPv4
    address.sin_addr.s_addr = INADDR_ANY; // Aceptamos cualquier dirección IP entrante
    address.sin_port = htons(port); // Establecemos el puerto en el que escuchará el servidor

    if (bind(server_fd, (struct sockaddr*)&address, sizeof(address)) < 0) { // Asociamos el socket a la dirección y puerto
        perror("Error en bind"); // Si hay un error al asociar el socket, mostramos un mensaje de error y salimos
        close(server_fd); // Cerramos el socket del servidor
        exit(EXIT_FAILURE); // Terminamos el programa con un error
    }

    if (listen(server_fd, 3) < 0) {// Escuchamos conexiones entrantes
        perror("Error en listen"); // Si hay un error al escuchar, mostramos un mensaje de error y salimos
        close(server_fd); // Cerramos el socket del servidor
        exit(EXIT_FAILURE); // Terminamos el programa con un error
    }

    if (onStart)// Si se ha proporcionado un callback para cuando el servidor inicia, lo llamamos
        onStart();// Llamamos al callback para indicar que el servidor ha iniciado

    while (1) {// Bucle infinito para aceptar conexiones entrantes
        if ((new_socket = accept(server_fd, (struct sockaddr*)&address, (socklen_t*)&addrlen)) < 0) { // Aceptamos una nueva conexión entrante
            perror("Error en accept"); // Si hay un error al aceptar la conexión, mostramos un mensaje de error y salimos
            close(server_fd); // Cerramos el socket del servidor
            exit(EXIT_FAILURE); // Terminamos el programa con un error
        }

        read(new_socket, buffer, sizeof(buffer) - 1); // Leemos la petición del cliente
        handle_request(app, new_socket, buffer); // Llamamos a la función que maneja la petición, pasando el descriptor de archivo del cliente y el buffer con la petición
        close(new_socket); // Cerramos el socket del cliente después de manejar la petición
    }

    close(server_fd); // Cerramos el socket del servidor (aunque en este caso nunca se alcanzará debido al bucle infinito)
}

// Handler para "/"
void root_handler(int client_fd) // Función que maneja las peticiones a la ruta raíz "/"
{
    const char* response = "HTTP/1.1 200 OK\r\n" // Respuesta HTTP 200 OK
                           "Content-Type: text/plain; charset=UTF-8\r\n" // Tipo de contenido de la respuesta
                           "Content-Length: 18\r\n" // Longitud del contenido de la respuesta
                           "\r\n" // Línea en blanco que indica el final de los encabezados
                           "Servidor listo 🚀"; // Mensaje personalizado
    write(client_fd, response, strlen(response)); // Enviamos la respuesta al cliente
}

// Callback cuando el servidor inicia
void on_server_start()// Función que se llama cuando el servidor ha iniciado
{
    printf("Servidor en http://localhost:3000\n");// Imprimimos un mensaje indicando que el servidor está listo
}

int main() // Función principal del servidor HTTP simple
{
    App app = express(); // Inicializamos la aplicación
    app_get(&app, "/", root_handler); // Registramos la ruta raíz "/" con su manejador
    app_listen(&app, 3000, on_server_start); // Iniciamos el servidor en el puerto 3000 y pasamos el callback para cuando el servidor inicia
    return 0; // Retornamos 0 para indicar que el programa ha terminado correctamente
}
