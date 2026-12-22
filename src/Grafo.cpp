#include <iostream>
#include <queue>
#include <limits>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <functional>

#include "../include/Grafo.h"

using namespace std;

Grafo::Grafo(int numeroNodos) {
    nodos.reserve(numeroNodos);
    adyacencia.reserve(numeroNodos);
}

int Grafo::agregarNodo(Nodo nodo) {
    if (indicePorOSM.find(nodo.idOSM) != indicePorOSM.end()) {
        cerr << "Error: el nodo OSM ya existe: "
             << nodo.idOSM << endl;
        return -1;
    }

    int indice = static_cast<int>(nodos.size());
    indicePorOSM[nodo.idOSM] = indice;

    nodos.push_back(nodo);
    adyacencia.emplace_back();

    return indice;
}

int Grafo::indiceNodoOSM(long long idOSM) const {
    auto it = indicePorOSM.find(idOSM);
    if (it == indicePorOSM.end()) {
        return -1;
    }
    return it->second;
}

const Nodo& Grafo::obtenerNodo(int indice) const {
    if (indice < 0 || indice >= static_cast<int>(nodos.size())) {
        throw out_of_range("Indice de nodo inexistente");
    }
    return nodos[indice];
}

const vector<Nodo>& Grafo::getNodos() const {
    return nodos;
}

int Grafo::getNumTramos() const {
    return siguienteIdTramo;
}

int Grafo::getNumAristas() const {
    return siguienteIdArista;
}

void Grafo::agregarArista(
    int origen,
    int destino,
    double distancia,
    double desnivel
) {
    agregarArista(origen, destino, distancia, desnivel, {});
}

void Grafo::agregarArista(
    int origen,
    int destino,
    double distancia,
    double desnivel,
    const vector<PuntoGeografico>& geometria,
    TipoSuperficie superficie,
    bool superficieExplicita,
    CalidadAltimetrica calidadAltimetrica,
    TipoVia tipoVia,
    bool viaCiclista
) {
    if (origen < 0 || destino < 0 ||
        origen >= static_cast<int>(nodos.size()) ||
        destino >= static_cast<int>(nodos.size())) {
        cerr << "Error: nodo inexistente al crear arista" << endl;
        return;
    }

    if (!isfinite(distancia) || !isfinite(desnivel) ||
        distancia < 0 || desnivel < 0) {
        cerr << "Error: distancia y desnivel deben ser positivos o cero" << endl;
        return;
    }

    int idTramo = siguienteIdTramo++;

    Arista arista;
    arista.id = siguienteIdArista++;
    arista.idTramo = idTramo;
    arista.destino = destino;
    arista.distancia = distancia;
    arista.desnivel = desnivel;
    arista.superficie = superficie;
    arista.superficieExplicita = superficieExplicita;
    arista.calidadAltimetrica = calidadAltimetrica;
    arista.tipoVia = tipoVia;
    arista.viaCiclista = viaCiclista;
    arista.geometria = geometria;

    adyacencia[origen].push_back(move(arista));
}

void Grafo::agregarTramoBidireccional(
    int origen,
    int destino,
    double distancia,
    double desnivelIda,
    double desnivelVuelta,
    const vector<PuntoGeografico>& geometria,
    const vector<PuntoGeografico>& geometriaInversa,
    TipoSuperficie superficie,
    bool superficieExplicita,
    CalidadAltimetrica calidadAltimetrica,
    TipoVia tipoVia,
    bool viaCiclista
) {
    if (origen < 0 || destino < 0 ||
        origen >= static_cast<int>(nodos.size()) ||
        destino >= static_cast<int>(nodos.size())) {
        cerr << "Error: nodo inexistente al crear tramo" << endl;
        return;
    }

    if (!isfinite(distancia) || !isfinite(desnivelIda) ||
        !isfinite(desnivelVuelta) || distancia < 0 ||
        desnivelIda < 0 || desnivelVuelta < 0) {
        cerr << "Error: pesos no validos" << endl;
        return;
    }

    int idTramo = siguienteIdTramo++;

    Arista ida;
    ida.id = siguienteIdArista++;
    ida.idTramo = idTramo;
    ida.destino = destino;
    ida.distancia = distancia;
    ida.desnivel = desnivelIda;
    ida.superficie = superficie;
    ida.superficieExplicita = superficieExplicita;
    ida.calidadAltimetrica = calidadAltimetrica;
    ida.tipoVia = tipoVia;
    ida.viaCiclista = viaCiclista;
    ida.geometria = geometria;
    adyacencia[origen].push_back(move(ida));

    Arista vuelta;
    vuelta.id = siguienteIdArista++;
    vuelta.idTramo = idTramo;
    vuelta.destino = origen;
    vuelta.distancia = distancia;
    vuelta.desnivel = desnivelVuelta;
    vuelta.superficie = superficie;
    vuelta.superficieExplicita = superficieExplicita;
    vuelta.calidadAltimetrica = calidadAltimetrica;
    vuelta.tipoVia = tipoVia;
    vuelta.viaCiclista = viaCiclista;
    vuelta.geometria = geometriaInversa;
    adyacencia[destino].push_back(move(vuelta));
}

void Grafo::mostrarGrafo() const {
    for (int i = 0; i < static_cast<int>(adyacencia.size()); i++) {
        cout << "Nodo " << i << ": ";
        for (const Arista& arista : adyacencia[i]) {
            cout << " -> " << arista.destino
                 << " (" << arista.distancia
                 << " km, +" << arista.desnivel << " m)";
        }
        cout << endl;
    }
}

vector<int> Grafo::dijkstra(
    int origen,
    int destino,
    double& distanciaTotal
) const {
    int n = static_cast<int>(adyacencia.size());
    distanciaTotal = -1;

    if (origen < 0 || destino < 0 || origen >= n || destino >= n) {
        return {};
    }

    vector<double> distancias(n, numeric_limits<double>::infinity());
    vector<int> anteriores(n, -1);

    priority_queue<
        pair<double, int>,
        vector<pair<double, int>>,
        greater<pair<double, int>>
    > cola;

    distancias[origen] = 0;
    cola.push({0, origen});

    while (!cola.empty()) {
        double distanciaActual = cola.top().first;
        int actual = cola.top().second;
        cola.pop();

        if (distanciaActual > distancias[actual]) {
            continue;
        }
        if (actual == destino) {
            break;
        }

        for (const Arista& arista : adyacencia[actual]) {
            int vecino = arista.destino;
            if (vecino < 0 || vecino >= n) {
                continue;
            }
            if (!isfinite(arista.distancia) || arista.distancia < 0) {
                continue;
            }

            double nuevaDistancia = distancias[actual] + arista.distancia;
            if (nuevaDistancia < distancias[vecino]) {
                distancias[vecino] = nuevaDistancia;
                anteriores[vecino] = actual;
                cola.push({nuevaDistancia, vecino});
            }
        }
    }

    if (distancias[destino] == numeric_limits<double>::infinity()) {
        return {};
    }

    distanciaTotal = distancias[destino];
    vector<int> camino;
    for (int actual = destino; actual != -1; actual = anteriores[actual]) {
        camino.push_back(actual);
    }
    reverse(camino.begin(), camino.end());

    return camino;
}

const vector<vector<Arista>>& Grafo::getAdyacencia() const {
    return adyacencia;
}