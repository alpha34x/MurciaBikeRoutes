#include "../include/Algoritmos.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <queue>
#include <random>
#include <set>
#include <unordered_set>

using namespace std;

namespace {

const double PI = 3.14159265358979323846;
const double KM_POR_GRADO = 111.195;
const double INF = numeric_limits<double>::infinity();

// Distancia real en km (formula de Haversine)
double distanciaKm(double lat1, double lon1, double lat2, double lon2) {
    double dLat = (lat2 - lat1) * PI / 180.0;
    double dLon = (lon2 - lon1) * PI / 180.0;
    double a = sin(dLat * 0.5) * sin(dLat * 0.5) +
               cos(lat1 * PI / 180.0) * cos(lat2 * PI / 180.0) *
               sin(dLon * 0.5) * sin(dLon * 0.5);
    a = max(0.0, min(1.0, a));
    return 6371.0088 * 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
}

double distanciaKm(const Nodo& a, const Nodo& b) {
    return distanciaKm(a.latitud, a.longitud, b.latitud, b.longitud);
}

// Aproximacion plana, mas rapida, para saber si dos puntos estan cerca
bool estaCerca(double lat1, double lon1, double lat2, double lon2,
               double radioKm, double cosLat) {
    double dy = (lat2 - lat1) * KM_POR_GRADO;
    double dx = (lon2 - lon1) * KM_POR_GRADO * cosLat;
    return dx * dx + dy * dy <= radioKm * radioKm;
}

// Casilla de una rejilla de unos 500 m: sirve para detectar zonas repetidas
pair<int, int> casilla(double lat, double lon) {
    return { static_cast<int>(floor(lat / 0.005)),
             static_cast<int>(floor(lon / 0.006)) };
}

bool esTipoTranquilo(TipoVia t) {
    return t == TipoVia::CYCLEWAY || t == TipoVia::TERCIARIA_RURAL ||
           t == TipoVia::SECUNDARIA || t == TipoVia::PISTA_SENDA;
}

// Penalizacion por girar mucho al pasar de la arista "antes" a la arista "a"
double penalizacionGiro(const Arista& antes, const Arista& a) {
    if (antes.geometria.size() < 2 || a.geometria.size() < 2) return 0.0;

    const PuntoGeografico& p1 = antes.geometria[antes.geometria.size() - 2];
    const PuntoGeografico& p2 = antes.geometria.back();
    const PuntoGeografico& p3 = a.geometria[1];

    double x1 = (p2.longitud - p1.longitud) * 0.789, y1 = p2.latitud - p1.latitud;
    double x2 = (p3.longitud - p2.longitud) * 0.789, y2 = p3.latitud - p2.latitud;
    double n1 = hypot(x1, y1), n2 = hypot(x2, y2);
    if (n1 < 1e-9 || n2 < 1e-9) return 0.0;

    double coseno = max(-1.0, min(1.0, (x1 * x2 + y1 * y2) / (n1 * n2)));
    double giro = acos(coseno) * (180.0 / PI);

    if (giro > 140.0) return 2.50;   // cambio de sentido
    if (giro > 70.0) return (a.tipoVia == TipoVia::URBANA) ? 0.25 : 0.08;
    return 0.0;
}

// Elemento de la cola de prioridad: sale primero el de menor f
struct Elemento {
    double f, g;
    int nodo;
    bool operator>(const Elemento& otro) const { return f > otro.f; }
};
using Cola = priority_queue<Elemento, vector<Elemento>, greater<Elemento>>;

// Preferencias con las que A* calcula el coste de cada arista
struct Perfil {
    double latOrigen, lonOrigen, latDestino, lonDestino, cosLat;
    double radioUrbano, radioExentoOrigen, radioExentoDestino;
    double penSubida = 0.0;
    double factorLlano = 1.0;
    double penSinAltitud = 0.0;
};

// Datos compartidos por todas las exploraciones de una misma peticion
struct Busqueda {
    const Grafo& grafo;
    const FiltroSuperficie& filtro;
    double distObj, desnObj;
    int limiteSegundos;
    chrono::steady_clock::time_point inicio = chrono::steady_clock::now();

    vector<Ruta> exactas, aproximadas;
    size_t nodosExpandidos = 0;

    // Lo ya recorrido por la ruta que se esta construyendo
    vector<char> tramoUsado, nodoUsado;
    set<pair<int, int>> casillasUsadas;

    double segundos() const {
        return chrono::duration<double>(chrono::steady_clock::now() - inicio).count();
    }
    bool sinTiempo() const { return segundos() >= limiteSegundos; }
};

// Recorre hacia atras las aristas de llegada para obtener el camino
vector<const Arista*> reconstruirCamino(const vector<const Arista*>& llegada,
                                        const vector<int>& previo, int destino) {
    vector<const Arista*> camino;
    for (int u = destino; previo[u] != -1; u = previo[u]) {
        camino.push_back(llegada[u]);
    }
    reverse(camino.begin(), camino.end());
    return camino;
}

// Crea la ruta a partir de sus aristas y calcula sus metricas
Ruta crearRuta(const Grafo& grafo, int origen, const vector<const Arista*>& aristas) {
    Ruta ruta;
    ruta.recorrido.push_back(origen);
    unordered_set<int> vistos;

    for (const Arista* a : aristas) {
        ruta.recorrido.push_back(a->destino);
        ruta.tramos.push_back(a->idTramo);
        ruta.distanciaTotal += a->distancia;
        ruta.desnivelTotal += a->desnivel;

        if (a->calidadAltimetrica == CalidadAltimetrica::SIN_ALTITUD) ruta.tramosSinAltitud++;
        if (a->calidadAltimetrica == CalidadAltimetrica::PARCIAL) ruta.tramosParciales++;

        if (esTipoTranquilo(a->tipoVia)) ruta.distanciaTranquila += a->distancia;
        else if (a->tipoVia == TipoVia::URBANA) ruta.distanciaUrbana += a->distancia;
        else if (a->tipoVia == TipoVia::PRIMARIA || a->tipoVia == TipoVia::TRUNK) {
            ruta.distanciaTrafico += a->distancia;
        }

        if (!vistos.insert(a->idTramo).second) ruta.distanciaRepetida += a->distancia;

        double radio = distanciaKm(grafo.obtenerNodo(origen), grafo.obtenerNodo(a->destino));
        ruta.radioMaximoKm = max(ruta.radioMaximoKm, radio);
    }

    if (ruta.distanciaTotal > 0.0) {
        ruta.factorAmplitud = ruta.radioMaximoKm / ruta.distanciaTotal;
    }
    return ruta;
}

// Cuanto menor es la puntuacion, mejor es la ruta
double puntuar(const Ruta& r, double distObj, double desnObj, bool circular) {
    double errDist = 0.0;
    if (distObj > 0.0) errDist = abs(r.distanciaTotal - distObj) / max(distObj, 1.0);

    double errDesn = r.desnivelTotal / 500.0;
    if (desnObj > 0.0) errDesn = abs(r.desnivelTotal - desnObj) / max(desnObj, 50.0);

    double dist = max(r.distanciaTotal, 1.0);
    double penRepetido = 2.8 * (r.distanciaRepetida / dist);
    double penTrafico = 2.0 * (r.distanciaTrafico / dist);
    double penUrbano = 1.4 * max(0.0, r.distanciaUrbana / dist - 0.10);
    double penAmplitud = 0.0;
    if (circular && r.factorAmplitud < 0.16) penAmplitud = (0.16 - r.factorAmplitud) * 7.0;

    return errDist * 1.25 + errDesn * 0.85 + penRepetido + penTrafico + penUrbano + penAmplitud;
}

bool cumpleObjetivo(const Ruta& r, double distObj, double desnObj, bool circular) {
    if (distObj > 0.0 && abs(r.distanciaTotal - distObj) / max(distObj, 1.0) > 0.12) {
        return false;
    }
    if (desnObj > 0.0) {
        double error = abs(r.desnivelTotal - desnObj);
        if (error / max(desnObj, 50.0) > 0.25 && error > 220.0) return false;
    }
    if (r.distanciaRepetida / max(r.distanciaTotal, 1.0) > 0.20) return false;
    return !(circular && r.factorAmplitud < 0.14);
}

// Puntua la ruta y la guarda como aproximada y, si cumple, tambien como exacta
void guardarRuta(Busqueda& b, Ruta r, bool circular) {
    r.puntuacion = puntuar(r, b.distObj, b.desnObj, circular);
    if (cumpleObjetivo(r, b.distObj, b.desnObj, circular)) b.exactas.push_back(r);
    b.aproximadas.push_back(r);
}

// Ordena por puntuacion y descarta las rutas muy parecidas (mas del 65% comun)
vector<Ruta> seleccionarDiversas(vector<Ruta> candidatas, int maximo) {
    sort(candidatas.begin(), candidatas.end(),
         [](const Ruta& a, const Ruta& b) { return a.puntuacion < b.puntuacion; });

    vector<Ruta> elegidas;
    vector<unordered_set<int>> tramosElegidos;

    for (const Ruta& r : candidatas) {
        if (static_cast<int>(elegidas.size()) >= maximo) break;
        unordered_set<int> tramos(r.tramos.begin(), r.tramos.end());
        if (tramos.empty()) continue;

        bool parecida = false;
        for (const auto& otra : tramosElegidos) {
            size_t comunes = 0;
            for (int t : tramos) comunes += otra.count(t);
            if (static_cast<double>(comunes) / min(tramos.size(), otra.size()) > 0.65) {
                parecida = true;
                break;
            }
        }
        if (!parecida) {
            tramosElegidos.push_back(tramos);
            elegidas.push_back(r);
        }
    }
    return elegidas;
}

// Coste de una arista: distancia ponderada segun el tipo de via y penalizaciones
double costeArista(const Busqueda& b, const Arista& a, const Perfil& p, int destino) {
    const Nodo& n = b.grafo.obtenerNodo(a.destino);
    auto cercaDe = [&](double lat, double lon, double radio) {
        return estaCerca(n.latitud, n.longitud, lat, lon, radio, p.cosLat);
    };
    bool cercaExtremos = cercaDe(p.latOrigen, p.lonOrigen, p.radioUrbano) ||
                         cercaDe(p.latDestino, p.lonDestino, p.radioUrbano);

    double mult = 2.50;
    switch (a.tipoVia) {
        case TipoVia::CYCLEWAY:        mult = 0.70; break;
        case TipoVia::TERCIARIA_RURAL: mult = 0.90; break;
        case TipoVia::PISTA_SENDA:
            mult = (a.superficie == TipoSuperficie::GRAVEL_PISTA) ? 0.95 : 1.10;
            break;
        case TipoVia::SECUNDARIA:      mult = 1.15; break;
        case TipoVia::URBANA:          mult = cercaExtremos ? 1.40 : 4.50; break;
        case TipoVia::PRIMARIA:        mult = 5.50; break;
        case TipoVia::TRUNK:           mult = 14.0; break;
        default: break;
    }

    bool sinAltitud = a.calidadAltimetrica == CalidadAltimetrica::SIN_ALTITUD;

    // En la variante de montaña se penaliza el terreno llano
    if (p.factorLlano > 1.0) {
        double pendiente = (a.distancia > 0.01) ? a.desnivel / (a.distancia * 10.0) : 0.0;
        if (sinAltitud || pendiente < 1.0) mult *= p.factorLlano;
    }

    // Evitar repetir calles (mucho) o pasar por zonas ya visitadas (menos)
    if (b.tramoUsado[a.idTramo]) {
        mult *= 30.0;
    }
    else if (!cercaDe(p.latOrigen, p.lonOrigen, p.radioExentoOrigen) &&
             !cercaDe(p.latDestino, p.lonDestino, p.radioExentoDestino) &&
             b.casillasUsadas.count(casilla(n.latitud, n.longitud))) {
        mult *= 3.5;
    }

    double coste = a.distancia * mult;
    if (a.tipoVia == TipoVia::URBANA) coste += cercaExtremos ? 0.03 : 0.08;
    else coste += 0.02;
    coste += p.penSubida * a.desnivel;
    if (sinAltitud) coste += p.penSinAltitud * a.distancia;
    if (a.destino != destino && b.nodoUsado[a.destino]) coste += 1.2;
    return coste;
}

// Devuelve las aristas del camino de menor coste entre origen y destino
bool aEstrella(Busqueda& b, int origen, int destino, const Perfil& p,
               vector<const Arista*>& camino) {
    camino.clear();
    if (origen == destino) return true;

    int n = static_cast<int>(b.grafo.getNodos().size());
    vector<double> g(n, INF);
    vector<int> previo(n, -1);
    vector<const Arista*> llegada(n, nullptr);

    // Heuristica: distancia en linea recta al destino
    auto h = [&](int u) {
        return 0.69 * distanciaKm(b.grafo.obtenerNodo(u), b.grafo.obtenerNodo(destino));
    };

    Cola cola;
    g[origen] = 0.0;
    cola.push({h(origen), 0.0, origen});

    while (!cola.empty()) {
        Elemento actual = cola.top();
        cola.pop();
        int u = actual.nodo;

        if (actual.g > g[u] + 1e-12) continue;
        b.nodosExpandidos++;

        if (u == destino) {
            camino = reconstruirCamino(llegada, previo, destino);
            return true;
        }

        for (const Arista& a : b.grafo.getAdyacencia()[u]) {
            int v = a.destino;
            if (!aristaPermitida(a, b.filtro) || v == u) continue;

            double peso = costeArista(b, a, p, destino);
            if (llegada[u]) peso += penalizacionGiro(*llegada[u], a);

            double nuevoG = actual.g + peso;
            if (nuevoG < g[v]) {
                g[v] = nuevoG;
                previo[v] = u;
                llegada[v] = &a;
                cola.push({nuevoG + h(v), nuevoG, v});
            }
        }
    }
    return false;
}

// Une con A* los puntos de la secuencia para formar una sola ruta
bool construirRuta(Busqueda& b, const vector<int>& puntos, const Perfil& p,
                   double distMaxima, Ruta& ruta) {
    size_t n = b.grafo.getNodos().size();
    b.tramoUsado.assign(b.grafo.getNumTramos(), 0);
    b.nodoUsado.assign(n, 0);
    b.casillasUsadas.clear();

    vector<const Arista*> total;
    double distancia = 0.0;

    for (size_t i = 0; i + 1 < puntos.size(); i++) {
        vector<const Arista*> parte;
        if (!aEstrella(b, puntos[i], puntos[i + 1], p, parte)) return false;

        for (const Arista* a : parte) distancia += a->distancia;
        if (distMaxima > 0.0 && distancia > distMaxima) return false;

        // Marcar lo recorrido para no repetirlo en las partes siguientes
        const Nodo& fin = b.grafo.obtenerNodo(puntos[i + 1]);
        double cosLat = cos(fin.latitud * PI / 180.0);
        b.nodoUsado[puntos[i]] = 1;

        for (const Arista* a : parte) {
            b.tramoUsado[a->idTramo] = 1;
            b.nodoUsado[a->destino] = 1;
            for (const PuntoGeografico& pt : a->geometria) {
                if (!estaCerca(pt.latitud, pt.longitud, fin.latitud, fin.longitud,
                               p.radioExentoDestino, cosLat)) {
                    b.casillasUsadas.insert(casilla(pt.latitud, pt.longitud));
                }
            }
            total.push_back(a);
        }
    }

    ruta = crearRuta(b.grafo, puntos.front(), total);
    return ruta.distanciaTotal > 0.0;
}


// Lista de vecinos usando solo las aristas permitidas (invertida: al reves)
vector<vector<int>> listaVecinos(const Grafo& grafo, const FiltroSuperficie& filtro,
                                 bool invertida) {
    int n = static_cast<int>(grafo.getNodos().size());
    vector<vector<int>> vecinos(n);
    for (int u = 0; u < n; u++) {
        for (const Arista& a : grafo.getAdyacencia()[u]) {
            if (!aristaPermitida(a, filtro) || a.destino == u) continue;
            if (invertida) vecinos[a.destino].push_back(u);
            else vecinos[u].push_back(a.destino);
        }
    }
    return vecinos;
}

// BFS: marca todos los nodos alcanzables desde el inicio
vector<char> bfs(int inicio, const vector<vector<int>>& vecinos) {
    vector<char> visitado(vecinos.size(), 0);
    queue<int> cola;
    visitado[inicio] = 1;
    cola.push(inicio);

    while (!cola.empty()) {
        int u = cola.front();
        cola.pop();
        for (int v : vecinos[u]) {
            if (!visitado[v]) {
                visitado[v] = 1;
                cola.push(v);
            }
        }
    }
    return visitado;
}

// Nodos que se pueden usar como puntos intermedios
struct Zona {
    vector<char> valido, bueno;
    double minLat = 90.0, maxLat = -90.0, minLon = 180.0, maxLon = -180.0;
    size_t numValidos = 0;

    bool fuera(double lat, double lon) const {
        return lat < minLat - 0.04 || lat > maxLat + 0.04 ||
               lon < minLon - 0.05 || lon > maxLon + 0.05;
    }
};

// Valido: se llega desde el origen (y, si hay destino, se puede ir de el al destino)
Zona calcularZona(const Grafo& grafo, int origen, int destino,
                  const FiltroSuperficie& filtro) {
    int n = static_cast<int>(grafo.getNodos().size());
    vector<vector<int>> vecinos = listaVecinos(grafo, filtro, false);
    vector<char> ida = bfs(origen, vecinos);
    vector<char> vuelta(n, 1);
    if (destino != -1) vuelta = bfs(destino, listaVecinos(grafo, filtro, true));

    vector<char> tranquilo(n, 0);
    for (int u = 0; u < n; u++) {
        for (const Arista& a : grafo.getAdyacencia()[u]) {
            if (aristaPermitida(a, filtro) && a.destino != u && esTipoTranquilo(a.tipoVia)) {
                tranquilo[u] = tranquilo[a.destino] = 1;
            }
        }
    }

    Zona z;
    z.valido.assign(n, 0);
    z.bueno.assign(n, 0);

    for (int u = 0; u < n; u++) {
        // Bueno: via tranquila y al menos dos salidas (no es callejon sin salida)
        for (int v : vecinos[u]) {
            if (tranquilo[u] && v != vecinos[u][0]) z.bueno[u] = 1;
        }
        if (ida[u] && vuelta[u]) {
            const Nodo& nd = grafo.obtenerNodo(u);
            z.valido[u] = 1;
            z.numValidos++;
            z.minLat = min(z.minLat, nd.latitud);
            z.maxLat = max(z.maxLat, nd.latitud);
            z.minLon = min(z.minLon, nd.longitud);
            z.maxLon = max(z.maxLon, nd.longitud);
        }
    }
    return z;
}

// Busca el mejor nodo cerca de un punto, ampliando el radio si no hay ninguno
int elegirPuntoIntermedio(const Busqueda& b, const Zona& z,
                          double lat, double lon, int origen, double altOrigen,
                          double metrosPorKm, const vector<int>& elegidos,
                          double separacionOtros, double separacionOrigen) {
    const vector<Nodo>& nodos = b.grafo.getNodos();
    double cosLat = cos(lat * PI / 180.0);

    for (double radio : {2.5, 5.0, 9.0, 15.0, 24.0}) {
        double dLat = radio / KM_POR_GRADO;
        double dLon = radio / max(1.0, KM_POR_GRADO * cosLat);
        int mejor = -1;
        double mejorValor = INF;

        for (int i = 0; i < static_cast<int>(nodos.size()); i++) {
            const Nodo& nd = nodos[i];
            if (!z.valido[i] || abs(nd.latitud - lat) > dLat || abs(nd.longitud - lon) > dLon) {
                continue;
            }
            if (distanciaKm(nd, nodos[origen]) < separacionOrigen) continue;
            if (any_of(elegidos.begin(), elegidos.end(), [&](int w) {
                    return distanciaKm(nd, nodos[w]) < separacionOtros;
                })) {
                continue;
            }

            double d = distanciaKm(nd.latitud, nd.longitud, lat, lon);
            if (d > radio) continue;

            double valor = d + (z.bueno[i] ? 0.0 : 5.0);
            if (nd.altitudConocida) {
                // Si se pide desnivel se premia subir; si se pide llano, no subir
                if (metrosPorKm >= 10.0) {
                    valor -= min(4.5, max(0.0, nd.altitud - altOrigen) / 220.0);
                }
                else if (metrosPorKm <= 4.0) {
                    valor += abs(nd.altitud - altOrigen) / 140.0;
                }
            }
            if (valor < mejorValor) {
                mejorValor = valor;
                mejor = i;
            }
        }
        if (mejor != -1) return mejor;
    }
    return -1;
}

Perfil crearPerfil(const Busqueda& b, const Nodo& origen, const Nodo& destino,
                   double distancia, bool montania) {
    double ref = (distancia > 0.0) ? distancia : 20.0;
    double metrosPorKm = (distancia > 0.0) ? b.desnObj / distancia : 0.0;

    Perfil p;
    p.latOrigen = origen.latitud;
    p.lonOrigen = origen.longitud;
    p.latDestino = destino.latitud;
    p.lonDestino = destino.longitud;
    p.cosLat = cos(origen.latitud * PI / 180.0);
    p.radioUrbano = min(1.5, max(0.4, ref * 0.08));
    p.radioExentoOrigen = min(1.2, max(0.3, ref * 0.08));
    p.radioExentoDestino = min(0.8, max(0.2, ref * 0.05));
    if (distancia > 0.0 && metrosPorKm <= 5.0) p.penSubida = 0.04;
    if (montania) p.factorLlano = 1.65;
    if (b.filtro.penalizarSinAltitud) {
        p.penSinAltitud = (montania || metrosPorKm > 10.0) ? 0.50 : 0.25;
    }
    return p;
}


// Rutas circulares: se prueban circulos en varias direcciones
void explorarCircular(Busqueda& b, int origen, const Zona& z, double distObj,
                      int direcciones, int intentos) {
    const Nodo& nOrigen = b.grafo.obtenerNodo(origen);
    double cosLat = cos(nOrigen.latitud * PI / 180.0);
    double kmLon = max(1.0, KM_POR_GRADO * cosLat);
    double altOrigen = nOrigen.altitudConocida ? nOrigen.altitud : 100.0;
    double metrosPorKm = (distObj > 0.0) ? b.desnObj / distObj : 0.0;
    int numPuntos = (distObj <= 25.0) ? 3 : 4;
    double radioBase = max(0.6, distObj / ((numPuntos == 3) ? 6.9 : 7.5));

    for (int d = 0; d < direcciones && !b.sinTiempo(); d++) {
        double angulo = (2.0 * PI * d) / direcciones;
        double radio = radioBase;
        bool montania = metrosPorKm >= 13.0;
        Ruta mejor;
        double mejorValor = INF;

        for (int it = 0; it < intentos && !b.sinTiempo(); it++) {
            double latCentro = nOrigen.latitud + (radio * sin(angulo)) / KM_POR_GRADO;
            double lonCentro = nOrigen.longitud + (radio * cos(angulo)) / kmLon;

            vector<int> elegidos;
            for (int k = 1; k < numPuntos; k++) {
                double a = angulo + PI + (2.0 * PI * k) / numPuntos;
                double lat = latCentro + (radio * sin(a)) / KM_POR_GRADO;
                double lon = lonCentro + (radio * cos(a)) / kmLon;
                if (z.fuera(lat, lon)) break;

                int punto = elegirPuntoIntermedio(
                    b, z, lat, lon, origen, altOrigen, metrosPorKm, elegidos,
                    max(0.4, radio * 0.40), max(0.5, radio * 0.45));
                if (punto == -1) break;
                elegidos.push_back(punto);
            }
            if (static_cast<int>(elegidos.size()) < numPuntos - 1) break;

            vector<int> puntos = {origen};
            puntos.insert(puntos.end(), elegidos.begin(), elegidos.end());
            puntos.push_back(origen);

            bool variante = montania && (it > 0 || d % 2 == 1);
            Perfil p = crearPerfil(b, nOrigen, nOrigen, distObj, variante);

            Ruta r;
            if (!construirRuta(b, puntos, p, max(distObj * 1.9, distObj + 15.0), r)) {
                radio = max(0.5, radio * 0.65);
                continue;
            }

            r.puntuacion = puntuar(r, distObj, b.desnObj, true);
            if (r.puntuacion < mejorValor) {
                mejorValor = r.puntuacion;
                mejor = r;
            }
            if (cumpleObjetivo(r, distObj, b.desnObj, true)) b.exactas.push_back(r);

            double ratio = distObj / max(r.distanciaTotal, 0.5);
            if (abs(ratio - 1.0) <= 0.08 && !variante) {
                if (metrosPorKm >= 11.0 && r.desnivelTotal < b.desnObj * 0.85 && !montania) {
                    montania = true;
                    continue;
                }
                break;
            }
            // Ajustar el tamanio del circulo para acercarse a la distancia pedida
            radio = max(0.5, min(40.0, radio * max(0.45, min(1.80, ratio))));
        }

        if (mejorValor < INF) b.aproximadas.push_back(mejor);
    }
}

// Rutas abiertas: origen -> punto medio -> punto final en varias direcciones
void explorarAbierta(Busqueda& b, int origen, const Zona& z) {
    const Nodo& nOrigen = b.grafo.obtenerNodo(origen);
    double kmLon = max(1.0, KM_POR_GRADO * cos(nOrigen.latitud * PI / 180.0));
    double altOrigen = nOrigen.altitudConocida ? nOrigen.altitud : 100.0;
    double metrosPorKm = (b.distObj > 0.0) ? b.desnObj / b.distObj : 0.0;

    for (int d = 0; d < 12 && !b.sinTiempo(); d++) {
        double angulo = (2.0 * PI * d) / 12;
        double recta = max(1.0, b.distObj / 1.32);

        for (int it = 0; it < 2; it++) {
            double lat = nOrigen.latitud + (recta * sin(angulo)) / KM_POR_GRADO;
            double lon = nOrigen.longitud + (recta * cos(angulo)) / kmLon;
            if (z.fuera(lat, lon)) break;

            double anguloMedio = angulo + ((d % 2 == 0) ? 0.25 : -0.25);
            double latMedio = nOrigen.latitud + (recta * 0.52 * sin(anguloMedio)) / KM_POR_GRADO;
            double lonMedio = nOrigen.longitud + (recta * 0.52 * cos(anguloMedio)) / kmLon;

            int medio = elegirPuntoIntermedio(b, z, latMedio, lonMedio, origen, altOrigen,
                                              metrosPorKm, {}, 0.5, max(0.5, recta * 0.20));
            if (medio == -1) break;
            int fin = elegirPuntoIntermedio(b, z, lat, lon, origen, altOrigen, metrosPorKm,
                                            {medio}, max(0.5, recta * 0.20),
                                            max(0.5, recta * 0.35));
            if (fin == -1) break;

            bool montania = metrosPorKm >= 13.0 && (d % 2 == 1 || it > 0);
            Perfil p = crearPerfil(b, nOrigen, b.grafo.obtenerNodo(fin), b.distObj, montania);

            Ruta r;
            if (!construirRuta(b, {origen, medio, fin}, p,
                               max(b.distObj * 1.9, b.distObj + 15.0), r)) {
                break;
            }
            guardarRuta(b, r, false);

            double ratio = b.distObj / max(r.distanciaTotal, 0.5);
            if (abs(ratio - 1.0) <= 0.10) break;
            recta = max(0.8, recta * max(0.45, min(1.80, ratio)));
        }
    }
}

// Rutas de A a B: la directa y varios desvios a los lados
void explorarAB(Busqueda& b, int origen, int destino, const Zona& z, double distMin) {
    const Nodo& nA = b.grafo.obtenerNodo(origen);
    const Nodo& nB = b.grafo.obtenerNodo(destino);
    double cosLat = cos(((nA.latitud + nB.latitud) * 0.5) * PI / 180.0);
    double recta = distanciaKm(nA, nB);
    double altRef = (nA.altitudConocida && nB.altitudConocida)
                        ? 0.5 * (nA.altitud + nB.altitud) : 100.0;
    double distMeta = (b.distObj > 0.0) ? b.distObj : max(distMin * 1.4, distMin + 10.0);
    double metrosPorKm = (distMeta > 0.0) ? b.desnObj / distMeta : 0.0;

    // 1. Ruta directa (y variante de montania si se pide bastante desnivel)
    int variantes = (b.desnObj < 150.0) ? 1 : 2;
    for (int v = 0; v < variantes; v++) {
        Perfil p = crearPerfil(b, nA, nB, b.distObj > 0.0 ? b.distObj : distMin, v == 1);
        Ruta r;
        if (construirRuta(b, {origen, destino}, p, 0.0, r)) guardarRuta(b, r, false);
    }

    // 2. Desvios perpendiculares a la linea A-B
    double x = (nB.longitud - nA.longitud) * KM_POR_GRADO * cosLat;
    double y = (nB.latitud - nA.latitud) * KM_POR_GRADO;
    double norma = sqrt(x * x + y * y);
    if (norma < 1e-3) return;

    double lado = (b.distObj > distMin * 1.05)
                      ? sqrt(max(1.0, pow(b.distObj / 2.6, 2.0) - pow(recta * 0.5, 2.0)))
                      : max(2.0, recta * 0.35);

    for (double signo : {1.0, -1.0}) {
        for (double escala : {0.75, 1.0, 1.35}) {
            if (b.sinTiempo()) return;

            double desvio = signo * lado * escala;
            double lat = 0.5 * (nA.latitud + nB.latitud) + desvio * (x / norma) / KM_POR_GRADO;
            double lon = 0.5 * (nA.longitud + nB.longitud) +
                         desvio * (-y / norma) / max(1.0, KM_POR_GRADO * cosLat);
            if (z.fuera(lat, lon)) continue;

            int punto = elegirPuntoIntermedio(b, z, lat, lon, origen, altRef, metrosPorKm,
                                              {}, 0.5, max(0.5, recta * 0.15));
            if (punto == -1 || punto == destino) continue;

            Perfil p = crearPerfil(b, nA, nB, b.distObj, metrosPorKm >= 13.0);
            double maxima = (b.distObj > 0.0) ? max(b.distObj * 1.9, b.distObj + 15.0)
                                              : max(distMin * 3.0, distMin + 50.0);
            Ruta r;
            if (construirRuta(b, {origen, punto, destino}, p, maxima, r)) {
                guardarRuta(b, r, false);
            }
        }
    }
}

// Elige las mejores rutas encontradas y prepara el resultado
void completarResultado(ResultadoBusqueda& res, const Busqueda& b, int maxResultados) {
    int maximo = max(1, min(maxResultados, MAX_RUTAS_RESULTADO));
    res.exploraciones = b.nodosExpandidos;
    res.rutas = seleccionarDiversas(b.exactas, maximo);
    res.aproximaciones = seleccionarDiversas(b.aproximadas, min(maximo, 8));
    res.duracionSegundos = b.segundos();
}

}


bool aristaPermitida(const Arista& arista, const FiltroSuperficie& filtro) {
    if (filtro.excluirSinAltitud &&
        arista.calidadAltimetrica == CalidadAltimetrica::SIN_ALTITUD) return false;
    if (!filtro.incluirSuperficieInferida && !arista.superficieExplicita) return false;

    switch (arista.superficie) {
        case TipoSuperficie::ASFALTO:      return filtro.permitirAsfalto;
        case TipoSuperficie::GRAVEL_PISTA: return filtro.permitirGravel;
        case TipoSuperficie::SENDA_MTB:    return filtro.permitirSenda;
        case TipoSuperficie::DESCONOCIDA:  return filtro.permitirDesconocida;
    }
    return false;
}

int buscarVerticeMasCercano(const Grafo& grafo, double latitud, double longitud,
                            const FiltroSuperficie& filtro, bool requiereSalientes,
                            bool requiereEntrantes, double& distancia) {
    int n = static_cast<int>(grafo.getNodos().size());
    vector<char> sale(n, 0), entra(n, 0);
    for (int u = 0; u < n; u++) {
        for (const Arista& a : grafo.getAdyacencia()[u]) {
            if (aristaPermitida(a, filtro)) sale[u] = entra[a.destino] = 1;
        }
    }

    int mejor = -1, mejorConectado = -1;
    double dMejor = INF, dConectado = INF;

    for (int i = 0; i < n; i++) {
        if ((requiereSalientes && !sale[i]) || (requiereEntrantes && !entra[i])) continue;

        const Nodo& nd = grafo.obtenerNodo(i);
        double d = distanciaKm(latitud, longitud, nd.latitud, nd.longitud);
        if (d < dMejor) { dMejor = d; mejor = i; }
        if (sale[i] && entra[i] && d < dConectado) { dConectado = d; mejorConectado = i; }
    }

    // Se prefiere un vertice con entrada y salida si esta a menos de 120 m mas
    if (mejorConectado != -1 && dConectado <= dMejor + 0.12) {
        distancia = dConectado;
        return mejorConectado;
    }
    distancia = (mejor != -1) ? dMejor : -1.0;
    return mejor;
}

bool verificarConectividadBFS(const Grafo& grafo, int origen, int destino,
                              const FiltroSuperficie& filtro, size_t& nodosAlcanzables) {
    int n = static_cast<int>(grafo.getNodos().size());
    nodosAlcanzables = 0;
    if (origen < 0 || destino < 0 || origen >= n || destino >= n) return false;

    vector<char> visitado = bfs(origen, listaVecinos(grafo, filtro, false));
    nodosAlcanzables = count(visitado.begin(), visitado.end(), 1);
    return visitado[destino];
}

// Dijkstra con tres criterios de peso
bool dijkstraCriterio(const Grafo& grafo, int origen, int destino,
                      const FiltroSuperficie& filtro, CriterioOptimo criterio,
                      Ruta& resultado) {
    int n = static_cast<int>(grafo.getNodos().size());
    if (origen < 0 || destino < 0 || origen >= n || destino >= n) return false;

    vector<double> dist(n, INF);
    vector<int> previo(n, -1);
    vector<const Arista*> llegada(n, nullptr);

    const Nodo& nA = grafo.obtenerNodo(origen);
    const Nodo& nB = grafo.obtenerNodo(destino);
    double cosLat = cos(nA.latitud * PI / 180.0);

    Cola cola;
    dist[origen] = 0.0;
    cola.push({0.0, 0.0, origen});

    while (!cola.empty()) {
        Elemento actual = cola.top();
        cola.pop();
        int u = actual.nodo;

        if (actual.g > dist[u] + 1e-12) continue;
        if (u == destino) break;

        for (const Arista& a : grafo.getAdyacencia()[u]) {
            int v = a.destino;
            if (!aristaPermitida(a, filtro) || v == u) continue;

            bool penalizar = filtro.penalizarSinAltitud &&
                             a.calidadAltimetrica == CalidadAltimetrica::SIN_ALTITUD;
            double peso = a.distancia;

            if (criterio == CriterioOptimo::MENOS_DESNIVEL) {
                peso = a.desnivel + 0.001 * a.distancia +
                       (penalizar ? 20.0 * a.distancia : 0.0);
            }
            else if (criterio == CriterioOptimo::EQUILIBRADA) {
                const Nodo& nv = grafo.obtenerNodo(v);
                bool cerca =
                    estaCerca(nv.latitud, nv.longitud, nA.latitud, nA.longitud, 1.2, cosLat) ||
                    estaCerca(nv.latitud, nv.longitud, nB.latitud, nB.longitud, 1.2, cosLat);

                double mult = 2.0;
                switch (a.tipoVia) {
                    case TipoVia::CYCLEWAY:        mult = 0.75; break;
                    case TipoVia::TERCIARIA_RURAL: mult = 0.90; break;
                    case TipoVia::SECUNDARIA:      mult = 1.10; break;
                    case TipoVia::PISTA_SENDA:     mult = 1.00; break;
                    case TipoVia::URBANA:          mult = cerca ? 1.35 : 3.50; break;
                    case TipoVia::PRIMARIA:        mult = 4.50; break;
                    case TipoVia::TRUNK:           mult = 12.0; break;
                    default: break;
                }
                peso = a.distancia * mult + 0.045 * a.desnivel +
                       (penalizar ? a.distancia : 0.0);
            }

            double nuevo = actual.g + peso;
            if (nuevo < dist[v]) {
                dist[v] = nuevo;
                previo[v] = u;
                llegada[v] = &a;
                cola.push({nuevo, nuevo, v});
            }
        }
    }

    if (dist[destino] == INF) return false;
    resultado = crearRuta(grafo, origen, reconstruirCamino(llegada, previo, destino));
    return true;
}

ResultadoBusqueda buscarRutaABConObjetivo(
    const Grafo& grafo, int origen, int destino, const FiltroSuperficie& filtro,
    double distanciaObjetivo, double desnivelObjetivo, int maxResultados,
    int tiempoMaximoSegundos, size_t) {
    Busqueda b{grafo, filtro, distanciaObjetivo, desnivelObjetivo,
               max(2, tiempoMaximoSegundos)};
    ResultadoBusqueda res;

    int n = static_cast<int>(grafo.getNodos().size());
    if (origen < 0 || destino < 0 || origen >= n || destino >= n) {
        res.mensaje = "Vertices de origen o destino no validos.";
        return res;
    }

    bool circular = (origen == destino);
    size_t alcanzables = 0;
    if (!circular && !verificarConectividadBFS(grafo, origen, destino, filtro, alcanzables)) {
        res.mensaje = "No hay conexion entre origen y destino con la superficie elegida.";
        return res;
    }

    Zona z = calcularZona(grafo, origen, destino, filtro);
    if (z.numValidos < 2) {
        res.mensaje = "El punto de inicio esta en una zona aislada para la superficie elegida.";
        return res;
    }

    res.distMinPosible = res.desnivelMinPosible = 0.0;

    if (circular) {
        // Si solo se fija el desnivel, se estima una distancia
        if (b.distObj <= 0.0) b.distObj = max(10.0, min(120.0, b.desnObj / 18.0));
        explorarCircular(b, origen, z, b.distObj, 12, 3);
    }
    else {
        Ruta corta, llana;
        if (dijkstraCriterio(grafo, origen, destino, filtro, CriterioOptimo::MAS_DIRECTA, corta)) {
            res.distMinPosible = corta.distanciaTotal;
        }
        if (dijkstraCriterio(grafo, origen, destino, filtro, CriterioOptimo::MENOS_DESNIVEL, llana)) {
            res.desnivelMinPosible = llana.desnivelTotal;
        }
        explorarAB(b, origen, destino, z, res.distMinPosible);
    }

    completarResultado(res, b, maxResultados);

    if (!res.rutas.empty()) {
        res.mensaje = "Rutas ciclistas encontradas (bucles/desvios limpios por carreteras tranquilas).";
    }
    else if (!res.aproximaciones.empty()) {
        res.mensaje = "No se alcanzo el margen exacto de km/desnivel, pero se muestran las alternativas ciclistas limpias mas cercanas.";
    }
    else {
        res.mensaje = "No fue posible construir una ruta ciclista valida con los filtros actuales.";
    }
    return res;
}

ResultadoBusqueda buscarRutasPorObjetivo(
    const Grafo& grafo, int origenFijo, const FiltroSuperficie& filtro,
    double distanciaObjetivo, double desnivelObjetivo, int maxResultados,
    int tiempoMaximoSegundos, size_t) {
    Busqueda b{grafo, filtro, distanciaObjetivo, desnivelObjetivo,
               max(2, tiempoMaximoSegundos)};
    ResultadoBusqueda res;

    int n = static_cast<int>(grafo.getNodos().size());
    if (n < 2) {
        res.mensaje = "El grafo no tiene suficientes vertices.";
        return res;
    }

    if (origenFijo >= 0 && origenFijo < n) {
        explorarAbierta(b, origenFijo, calcularZona(grafo, origenFijo, -1, filtro));
    }
    else {
        // Modo aleatorio: hasta 3 salidas en vias tranquilas, separadas 8 km
        vector<int> candidatos;
        for (int u = 0; u < n; u++) {
            for (const Arista& a : grafo.getAdyacencia()[u]) {
                if (aristaPermitida(a, filtro) && esTipoTranquilo(a.tipoVia)) {
                    candidatos.push_back(u);
                    break;
                }
            }
        }
        if (candidatos.empty()) {
            res.mensaje = "No hay vertices de salida validos para esa superficie.";
            return res;
        }

        mt19937 rng(random_device{}());
        shuffle(candidatos.begin(), candidatos.end(), rng);

        vector<int> salidas;
        for (int u : candidatos) {
            if (salidas.size() >= 3) break;
            if (any_of(salidas.begin(), salidas.end(), [&](int s) {
                    return distanciaKm(grafo.obtenerNodo(u), grafo.obtenerNodo(s)) < 8.0;
                })) {
                continue;
            }

            Zona z = calcularZona(grafo, u, u, filtro);
            if (z.numValidos < 500) continue;

            salidas.push_back(u);
            explorarCircular(b, u, z, distanciaObjetivo, 6, 2);
        }
    }

    completarResultado(res, b, maxResultados);

    if (!res.rutas.empty()) {
        res.mensaje = "Rutas ciclistas limpias generadas con exito.";
    }
    else if (!res.aproximaciones.empty()) {
        res.mensaje = "No hubo rutas dentro del margen exacto; se muestran las opciones ciclistas limpias mas cercanas.";
    }
    else {
        res.mensaje = "No se encontraron rutas con los criterios actuales.";
    }
    return res;
}

bool seleccionarRutaAleatoria(const vector<Ruta>& rutas, Ruta& elegida) {
    if (rutas.empty()) return false;
    mt19937 rng(random_device{}());
    uniform_int_distribution<size_t> dist(0, rutas.size() - 1);
    elegida = rutas[dist(rng)];
    return true;
}

void mostrarResumenRuta(const Ruta& ruta, const string& titulo) {
    if (!titulo.empty()) cout << "\n--- " << titulo << " ---\n";

    double dist = max(ruta.distanciaTotal, 1e-6);

    cout << fixed << setprecision(2)
         << "Distancia: " << ruta.distanciaTotal << " km"
         << " | Desnivel+: " << setprecision(0) << ruta.desnivelTotal << " m"
         << setprecision(2) << " | Puntuacion: " << ruta.puntuacion << "\n";

    cout << setprecision(1)
         << "Calidad vial -> Tranquila: " << 100.0 * ruta.distanciaTranquila / dist << "%"
         << " | Urbana: " << 100.0 * ruta.distanciaUrbana / dist << "%"
         << " | Trafico alto: " << 100.0 * ruta.distanciaTrafico / dist << "%"
         << " | Repetido: " << 100.0 * ruta.distanciaRepetida / dist << "%\n";

    cout << setprecision(2)
         << "Radio maximo desde salida: " << ruta.radioMaximoKm << " km"
         << " | Amplitud: " << ruta.factorAmplitud
         << " | Tramos: " << ruta.tramos.size() << "\n";

    if (ruta.tramosSinAltitud > 0 || ruta.tramosParciales > 0) {
        cout << "[Aviso MDT] Tramos sin altitud: " << ruta.tramosSinAltitud
             << " | parciales: " << ruta.tramosParciales << "\n";
    }
}

void mostrarRutas(const vector<Ruta>& rutas) {
    if (rutas.empty()) return;
    cout << "\n===== RUTAS SUGERIDAS (" << rutas.size() << ") =====\n";
    for (size_t i = 0; i < rutas.size(); i++) {
        mostrarResumenRuta(rutas[i], "Ruta " + to_string(i + 1));
    }
}