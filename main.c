#include <stdio.h> # stdio.h se usara para imprimir mensajes
#include <stdlib.h> # stdlib.h se usara para funciones de manejo de memoria y salida
#include <string.h> # string.h se usara para manejar cadenas
#include <unistd.h> # unistd.h se usara para funciones POSIX como read y write
#include <arpa/inet.h> # arpa/inet.h se usara para funciones de red

int main() { //Función principal del servidor HTTP simple
    int server_fd, new_socket; // serv
    struct sockaddr_in address;
    int addrlen = sizeof(address);
    char buffer[1024] = {0};

    // Respuesta HTTP simple
    const char *http_response = 
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/plain; charset=UTF-8\r\n"
        "Content-Length: 18\r\n"
        "Connection: close\r\n"
        "\r\n"
        "Servidor listo 🚀";

    // Crear socket
    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
        perror("Error creando el socket");
        exit(EXIT_FAILURE);
    }

    // Configuración del socket
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY; // Aceptar cualquier IP
    address.sin_port = htons(3000);       // Puerto

    // Asociar socket al puerto
    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Error en bind");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    // Escuchar conexiones
    if (listen(server_fd, 3) < 0) {
        perror("Error en listen");
        close(server_fd);
        exit(EXIT_FAILURE);
    }

    printf("Servidor en http://localhost:3000\n");

    while (1) {
        // Aceptar conexión
        if ((new_socket = accept(server_fd, (struct sockaddr *)&address, (socklen_t*)&addrlen)) < 0) {
            perror("Error en accept");
            close(server_fd);
            exit(EXIT_FAILURE);
        }

        // Leer petición (no la procesamos mucho, solo leer para vaciar el buffer)
        read(new_socket, buffer, sizeof(buffer));
        printf("Petición recibida:\n%s\n", buffer);

        // Enviar respuesta
        write(new_socket, http_response, strlen(http_response));

        // Cerrar conexión
        close(new_socket);
    }

    close(server_fd);
    return 0;
}
