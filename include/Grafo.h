#ifndef GRAFO_H
#define GRAFO_H

#include <vector>
#include <unordered_map>

#include "Nodo.h"
#include "Arista.h"

using namespace std;

class Grafo {
private:
    vector<Nodo> nodos;
    vector<vector<Arista>> adyacencia;
    unordered_map<long long, int> indicePorOSM;

    int siguienteIdArista = 0;
    int siguienteIdTramo = 0;

public:
    Grafo(int numeroNodos = 0);

    int agregarNodo(Nodo nodo);

    int indiceNodoOSM(long long idOSM) const;

    const Nodo& obtenerNodo(int indice) const;

    const vector<Nodo>& getNodos() const;

    int getNumTramos() const;

    int getNumAristas() const;

    void agregarArista(
        int origen,
        int destino,
        double distancia,
        double desnivel
    );

    void agregarArista(
        int origen,
        int destino,
        double distancia,
        double desnivel,
        const vector<PuntoGeografico>& geometria,
        TipoSuperficie superficie = TipoSuperficie::DESCONOCIDA,
        bool superficieExplicita = false,
        CalidadAltimetrica calidadAltimetrica = CalidadAltimetrica::COMPLETA,
        TipoVia tipoVia = TipoVia::OTRA,
        bool viaCiclista = false
    );

    void agregarTramoBidireccional(
        int origen,
        int destino,
        double distancia,
        double desnivelIda,
        double desnivelVuelta,
        const vector<PuntoGeografico>& geometria,
        const vector<PuntoGeografico>& geometriaInversa,
        TipoSuperficie superficie = TipoSuperficie::DESCONOCIDA,
        bool superficieExplicita = false,
        CalidadAltimetrica calidadAltimetrica = CalidadAltimetrica::COMPLETA,
        TipoVia tipoVia = TipoVia::OTRA,
        bool viaCiclista = false
    );

    void mostrarGrafo() const;

    vector<int> dijkstra(
        int origen,
        int destino,
        double& distanciaTotal
    ) const;

    const vector<vector<Arista>>& getAdyacencia() const;
};

#endif