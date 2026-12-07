#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <time.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib") // Para MSVC, en VS Code con GCC usamos -lws2_32

// Estructura para los datos que devuelve RPOS (empaquetado para evitar relleno)
// X-Plane envía: 3 doubles (longitud, latitud, elevación) + 11 floats
#pragma pack(push, 1)
typedef struct {
    double longitude;
    double latitude;
    double elevation;
    float elevation_agl;
    float pitch;
    float heading;
    float roll;
    float speed_east;
    float speed_up;
    float speed_south;
    float roll_rate;
    float pitch_rate;
    float yaw_rate;
} RPOSData;
#pragma pack(pop)

int main() {
    WSADATA wsaData;
    SOCKET sock;
    struct sockaddr_in xplaneAddr;
    int xplaneAddrLen = sizeof(xplaneAddr);
    char recvBuf[1024];
    DWORD timeout = 1000;
    float delay = 0.0;

    // 1. Inicializar Winsock
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        printf("Error: WSAStartup falló.\n");
        return 1;
    }

    // 2. Crear socket UDP
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof(timeout));
    if (sock == INVALID_SOCKET) {
        printf("Error: No se pudo crear el socket.\n");
        WSACleanup();
        return 1;
    }

    // 3. Bind a un puerto local aleatorio (CRUCIAL: X-Plane responde al puerto de origen)
    struct sockaddr_in localAddr;
    localAddr.sin_family = AF_INET;
    localAddr.sin_addr.s_addr = htonl(INADDR_ANY);
    localAddr.sin_port = 0; // 0 = el sistema elige un puerto libre
    if (bind(sock, (struct sockaddr*)&localAddr, sizeof(localAddr)) == SOCKET_ERROR) {
        printf("Error: bind falló.\n");
        closesocket(sock);
        WSACleanup();
        return 1;
    }

    // 4. Configurar dirección de X-Plane (localhost, puerto 49000)
    xplaneAddr.sin_family = AF_INET;
    xplaneAddr.sin_port = htons(49000);
    xplaneAddr.sin_addr.s_addr = inet_addr("127.0.0.1");

    // 5. Construir y enviar mensaje RPOS
    // Formato: "RPOS" + '\0' + "60" + '\0' (pedimos 60 actualizaciones por segundo)
    char rposMsg[16];
    memset(rposMsg, 0, sizeof(rposMsg));
    memcpy(rposMsg, "RPOS", 4);      // Bytes 0-3: "RPOS"
    // Byte 4 ya es 0 (terminador nulo del preámbulo)
    strcpy(rposMsg + 5, "60");       // Bytes 5-6: "60", byte 7 será '\0' por el memset

    if (sendto(sock, rposMsg, 8, 0, (struct sockaddr*)&xplaneAddr, sizeof(xplaneAddr)) == SOCKET_ERROR) {
        printf("Error al enviar RPOS. ¿Está X-Plane abierto?\n");
        closesocket(sock);
        WSACleanup();
        return 1;
    }
    printf("Solicitud RPOS enviada a X-Plane (127.0.0.1:49000).\n");
    printf("Esperando datos de posición...\n\n");

    ULONGLONG last_pack = GetTickCount64();
    ULONGLONG last_print = GetTickCount64(); 
    // 6. Bucle de recepción
    while (1) {
        int recvLen = recvfrom(sock, recvBuf, sizeof(recvBuf), 0, (struct sockaddr*)&xplaneAddr, &xplaneAddrLen);
        if (recvLen == SOCKET_ERROR) {
            int err = WSAGetLastError();
            if(err == WSAETIMEDOUT)
            {
                printf("Timeout\n");
                break;
            }
            printf("Error en recvfrom.\n");
            break;
        }

        // Verificar que sea un paquete RPOS
        if (recvLen > 5 && memcmp(recvBuf, "RPOS", 4) == 0) {
            // El preámbulo es de 5 bytes (RPOS + \0), luego vienen los datos.
            // El offset 5 puede variar según la versión, pero en X-Plane 11 suele ser 5.
            // Ajustamos el puntero para leer la estructura.
            ULONGLONG ahora = GetTickCount64();
            double delay_ms = (double)(ahora - last_pack);
            last_pack = ahora; 
            if(ahora - last_print >= 1000)
            {
                last_print = ahora;
                RPOSData *pos = (RPOSData*)(recvBuf + 5);
                printf("Delay: %6.2f ms | Lat: %.6f | Lon: %.6f | Alt: %.1f m | Heading: %.1f° | Pitch: %.1f° | Roll: %.1f°\n",
                    delay_ms,
                    pos->latitude,
                    pos->longitude,
                    pos->elevation,
                    pos->heading,
                    pos->pitch,
                    pos->roll);
            }
        }
    }

    // 7. Limpieza (nunca se alcanza en este bucle infinito)
    closesocket(sock);
    WSACleanup();
    return 0;
}