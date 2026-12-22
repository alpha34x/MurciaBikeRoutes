#ifndef ALGORITMOS_H
#define ALGORITMOS_H

#include <vector>
#include <string>
#include <cstddef>

#include "Grafo.h"

using namespace std;

constexpr double DISTANCIA_MAXIMA_RUTA = 150.0;
constexpr double DESNIVEL_MAXIMO_RUTA = 2000.0;
constexpr int MAX_RUTAS_RESULTADO = 20;

struct FiltroSuperficie {
    bool permitirAsfalto = true;
    bool permitirGravel = true;
    bool permitirSenda = true;
    bool permitirDesconocida = true;
    bool incluirSuperficieInferida = true;
    bool excluirSinAltitud = false;
    bool penalizarSinAltitud = true;
};

enum class CriterioOptimo {
    MAS_DIRECTA,
    MENOS_DESNIVEL,
    EQUILIBRADA
};

struct Ruta {
    vector<int> recorrido;
    vector<int> tramos;
    double distanciaTotal = 0.0;
    double desnivelTotal = 0.0;
    double puntuacion = 0.0;

    int tramosSinAltitud = 0;
    int tramosParciales = 0;
    int tramosAsfalto = 0;
    int tramosGravel = 0;
    int tramosSenda = 0;
    int tramosDesconocida = 0;

    double distanciaRepetida = 0.0;
    double distanciaTranquila = 0.0;
    double distanciaUrbana = 0.0;
    double distanciaTrafico = 0.0;
    double radioMaximoKm = 0.0;
    double factorAmplitud = 0.0;
    int tramosRepetidos = 0;
    bool esCircular = false;
};

struct ResultadoBusqueda {
    vector<Ruta> rutas;
    vector<Ruta> aproximaciones;
    bool conectadas = true;
    bool exacta = false;
    bool imposible = false;

    double distMinPosible = -1.0;
    double desnivelMinPosible = -1.0;
    double maxDesnivelEncontrado = 0.0;
    double duracionSegundos = 0.0;
    size_t exploraciones = 0;
    size_t nodosAlcanzables = 0;
    string mensaje;
};

bool aristaPermitida(
    const Arista& arista,
    const FiltroSuperficie& filtro
);

int buscarVerticeMasCercano(
    const Grafo& grafo,
    double latitud,
    double longitud,
    const FiltroSuperficie& filtro,
    bool requiereSalientes,
    bool requiereEntrantes,
    double& distanciaKm
);

bool verificarConectividadBFS(
    const Grafo& grafo,
    int origen,
    int destino,
    const FiltroSuperficie& filtro,
    size_t& nodosAlcanzables
);

bool dijkstraCriterio(
    const Grafo& grafo,
    int origen,
    int destino,
    const FiltroSuperficie& filtro,
    CriterioOptimo criterio,
    Ruta& rutaResultado
);

ResultadoBusqueda buscarRutaABConObjetivo(
    const Grafo& grafo,
    int origen,
    int destino,
    const FiltroSuperficie& filtro,
    double distanciaObjetivo,
    double desnivelObjetivo,
    int maxResultados,
    int tiempoMaximoSegundos,
    size_t maxExploraciones
);

ResultadoBusqueda buscarRutasPorObjetivo(
    const Grafo& grafo,
    int origenFijo,
    const FiltroSuperficie& filtro,
    double distanciaObjetivo,
    double desnivelObjetivo,
    int maxResultados,
    int tiempoMaximoSegundos,
    size_t maxExploraciones
);

bool seleccionarRutaAleatoria(
    const vector<Ruta>& rutas,
    Ruta& rutaSeleccionada
);

void mostrarResumenRuta(const Ruta& ruta, const string& titulo = "");
void mostrarRutas(const vector<Ruta>& rutas);

#endif