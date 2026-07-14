#include <mpi.h>
#include <fmt/core.h>
#include <complex>
#include <iostream>
#include <vector>
#include <cmath>
#include <cstring>
#include <SFML/Graphics.hpp>

#ifdef _WIN32
#include <windows.h>
#endif

#define ANCHO_V 1600
#define ALTO_V 900

double min_x = -1.5, max_x = 1.5;
double min_y = -1.0, max_y = 1.0;
int limite_iter = 50;
int estado_ejec = 1;

const std::complex<double> ra1(1.0, 0.0);
const std::complex<double> ra2(-0.5, std::sqrt(3.0) / 2.0);
const std::complex<double> ra3(-0.5, -std::sqrt(3.0) / 2.0);
const double UMBRAL = 1e-4;

uint32_t invertir_bytes(uint32_t val) {
    return ((val & 0x000000FF) << 24) | ((val & 0x0000FF00) << 8) |
           ((val & 0x00FF0000) >> 8) | ((val & 0xFF000000) >> 24);
}

std::vector<uint32_t> tabla_colores = {
    invertir_bytes(0xFF1010FF), invertir_bytes(0xF31017FF), invertir_bytes(0xE8101EFF), invertir_bytes(0xDC1126FF),
    invertir_bytes(0xD1112DFF), invertir_bytes(0xC51235FF), invertir_bytes(0xBA123CFF), invertir_bytes(0xAE1343FF),
    invertir_bytes(0xA3134BFF), invertir_bytes(0x971452FF), invertir_bytes(0x8C145AFF), invertir_bytes(0x801461FF),
    invertir_bytes(0x74ADD1FF), invertir_bytes(0x5588BEFF), invertir_bytes(0x3E60AAFF), invertir_bytes(0x313695FF)
};

uint32_t calcular_punto(double px, double py, long long &contador_local) {
    std::complex<double> z_val(px, py);
    int cnt = 0;
    int indice_raiz = -1;

    while (cnt < limite_iter && std::abs(z_val) <= 2.0) {
        if (std::abs(z_val - ra1) < UMBRAL) { indice_raiz = 0; break; }
        if (std::abs(z_val - ra2) < UMBRAL) { indice_raiz = 1; break; }
        if (std::abs(z_val - ra3) < UMBRAL) { indice_raiz = 2; break; }

        std::complex<double> z3 = z_val * z_val * z_val;
        std::complex<double> den = 3.0 * z_val * z_val;
        
        if (std::abs(den) == 0.0) break; 

        z_val = z_val - (z3 - 1.0) / den;
        cnt++;
    }

    contador_local += cnt;

    if (indice_raiz != -1) {
        return tabla_colores[(indice_raiz * 5 + cnt) % 16];
    }
    return 0xFF000000; 
}

void procesar_bloque_mpi(uint32_t w, uint32_t h, uint32_t inicio_fila, uint32_t fin_fila, uint32_t *buffer_pixeles, long long &contador_local) {
    double paso_x = (max_x - min_x) / w;
    double paso_y = (max_y - min_y) / h;

    for (int j = inicio_fila; j < fin_fila; j++) {
        for (int i = 0; i < w; i++) {
            double posX = min_x + i * paso_x;
            double posY = max_y - j * paso_y;
            buffer_pixeles[(j - inicio_fila) * w + i] = calcular_punto(posX, posY, contador_local);
        }
    }
}

int main(int argc, char **argv) {
    MPI_Init(&argc, &argv);

    int total_procesos, id_proceso;
    MPI_Comm_size(MPI_COMM_WORLD, &total_procesos);
    MPI_Comm_rank(MPI_COMM_WORLD, &id_proceso);

    int bloque = std::ceil((ALTO_V * 1.0) / total_procesos);
    int inicio_f = id_proceso * bloque;
    int final_f = inicio_f + bloque;
    int resto = bloque * total_procesos - ALTO_V;

    if (final_f > ALTO_V) final_f = ALTO_V;

    uint32_t *buffer_pix = new uint32_t[ANCHO_V * bloque];
    uint32_t *buffer_tex = nullptr;

    sf::RenderWindow* ventana = nullptr;
    sf::Texture* textura = nullptr;
    sf::Sprite* sprite = nullptr;
    sf::Font fuente;

    if (id_proceso == 0) {
        buffer_tex = new uint32_t[ANCHO_V * ALTO_V];
        std::memset(buffer_tex, 0, ANCHO_V * ALTO_V * sizeof(uint32_t));
        
        ventana = new sf::RenderWindow(sf::VideoMode({ANCHO_V, ALTO_V}), "Fractal de Newton - MPI");
        
        #ifdef _WIN32
        HWND handle = ventana->getNativeHandle();
        ShowWindow(handle, SW_MAXIMIZE);
        #endif

        textura = new sf::Texture({ANCHO_V, ALTO_V});
        sprite = new sf::Sprite(*textura);
        fuente.openFromFile("arial.ttf"); 
    }

    sf::Clock crono;
    int contador_f = 0, fps_actual = 0;

    while (true) {
        double info_bcast[6];

        if (id_proceso == 0) {
            while (const std::optional evento = ventana->pollEvent()) {
                if (evento->is<sf::Event::Closed>()) {
                    estado_ejec = 0;
                    ventana->close();
                } else if (evento->is<sf::Event::KeyReleased>()) {
                    auto k = evento->getIf<sf::Event::KeyReleased>();
                    if (k->scancode == sf::Keyboard::Scan::Up) limite_iter += 10;
                    if (k->scancode == sf::Keyboard::Scan::Down) limite_iter = std::max(10, limite_iter - 10);
                }
            }

            info_bcast[0] = limite_iter;
            info_bcast[1] = min_x;
            info_bcast[2] = max_x;
            info_bcast[3] = min_y;
            info_bcast[4] = max_y;
            info_bcast[5] = estado_ejec;
        }

        MPI_Bcast(info_bcast, 6, MPI_DOUBLE, 0, MPI_COMM_WORLD);

        limite_iter = (int)info_bcast[0];
        min_x = info_bcast[1];
        max_x = info_bcast[2];
        min_y = info_bcast[3];
        max_y = info_bcast[4];
        estado_ejec = (int)info_bcast[5];

        if (estado_ejec == 0) break;

        long long iteraciones_locales = 0;
        double tiempo_inicio = MPI_Wtime();
        
        procesar_bloque_mpi(ANCHO_V, ALTO_V, inicio_f, final_f, buffer_pix, iteraciones_locales);
        
        double tiempo_proc = (MPI_Wtime() - tiempo_inicio) * 1000.0; 

        long long suma_iters_global = 0;
        double max_tiempo_global = 0.0;

        MPI_Reduce(&iteraciones_locales, &suma_iters_global, 1, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);
        MPI_Reduce(&tiempo_proc, &max_tiempo_global, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

        if (id_proceso == 0) {
            std::memcpy(buffer_tex, buffer_pix, ANCHO_V * bloque * sizeof(uint32_t));

            for (int i = 1; i < total_procesos; i++) {
                int tam_bloque = bloque;
                if (i == total_procesos - 1) tam_bloque = bloque - resto;

                MPI_Recv(buffer_pix, ANCHO_V * bloque, MPI_UNSIGNED, i, 0, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
                std::memcpy(buffer_tex + i * bloque * ANCHO_V, buffer_pix, tam_bloque * ANCHO_V * sizeof(uint32_t));
            }

            textura->update((const uint8_t*)buffer_tex);

            contador_f++;
            if (crono.getElapsedTime().asSeconds() >= 1.0f) {
                fps_actual = contador_f;
                contador_f = 0;
                crono.restart();
            }

            sf::Text overlay(fuente, fmt::format("RANK 0\nIteraciones: {}\nComputo: {:.2f} ms\nTotal Iters: {}\nFPS: {}", 
                                       limite_iter, max_tiempo_global, suma_iters_global, fps_actual), 20);
            overlay.setFillColor(sf::Color::White);
            overlay.setPosition({10, 10});

            sf::Text guia(fuente, "Arriba/abajo para ajustar iteraciones", 18);
            guia.setFillColor(sf::Color::Yellow);
            guia.setPosition({10, ALTO_V - 30.f});

            ventana->clear();
            ventana->draw(*sprite);
            ventana->draw(overlay);
            ventana->draw(guia);
            ventana->display();
        } else {
            MPI_Send(buffer_pix, ANCHO_V * bloque, MPI_UNSIGNED, 0, 0, MPI_COMM_WORLD);
        }
    }

    delete[] buffer_pix;
    if (id_proceso == 0) {
        delete[] buffer_tex;
        delete sprite;
        delete textura;
        delete ventana;
    }

    MPI_Finalize();
    return 0;
}