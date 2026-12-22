#include <iostream>
#include <fstream>
#include <vector>
#include <iomanip>
#include <cmath>
#include <string>
#include <limits>

#include "include/Grafo.h"
#include "include/CargadorOSM.h"
#include "include/Algoritmos.h"
#include "include/ExportadorHTML.h"

using namespace std;

struct Ciudad {
    string nombre;
    double latitud = 0.0;
    double longitud = 0.0;
};

static string recortarEspacios(const string& texto) {
    size_t inicio = 0;
    while (inicio < texto.size() &&
           (texto[inicio] == ' ' || texto[inicio] == '\t' || texto[inicio] == '\r' || texto[inicio] == '\n')) {
        inicio++;
    }
    size_t fin = texto.size();
    while (fin > inicio &&
           (texto[fin - 1] == ' ' || texto[fin - 1] == '\t' || texto[fin - 1] == '\r' || texto[fin - 1] == '\n')) {
        fin--;
    }
    return texto.substr(inicio, fin - inicio);
}

static vector<string> separarLineaCSV(const string& lineaOriginal) {
    string linea = lineaOriginal;
    if (!linea.empty() && linea.back() == '\r') {
        linea.pop_back();
    }

    vector<string> campos;
    string campo;
    bool entreComillas = false;

    for (size_t i = 0; i < linea.size(); i++) {
        char c = linea[i];
        if (c == '"') {
            if (entreComillas && i + 1 < linea.size() && linea[i + 1] == '"') {
                campo += '"';
                i++;
            } else {
                entreComillas = !entreComillas;
            }
        } else if (c == ',' && !entreComillas) {
            campos.push_back(campo);
            campo.clear();
        } else {
            campo += c;
        }
    }

    campos.push_back(campo);
    return campos;
}

static bool cargarCiudadesCSV(const string& rutaCSV, vector<Ciudad>& ciudadesOut) {
    ciudadesOut.clear();
    ifstream archivo(rutaCSV);
    if (!archivo.is_open()) {
        cerr << "No se pudo abrir el archivo de ciudades: " << rutaCSV << "\n";
        return false;
    }

    string linea;
    bool primeraLinea = true;
    int numLinea = 0;

    while (getline(archivo, linea)) {
        numLinea++;
        linea = recortarEspacios(linea);
        if (linea.empty() || linea[0] == '#') {
            continue;
        }

        vector<string> campos = separarLineaCSV(linea);
        if (campos.size() < 3) {
            cerr << "Linea " << numLinea << " invalida en " << rutaCSV << "\n";
            return false;
        }

        string nombre = recortarEspacios(campos[0]);
        string sLat = recortarEspacios(campos[1]);
        string sLon = recortarEspacios(campos[2]);

        // Saltar cabecera si existe
        if (primeraLinea && nombre == "nombre") {
            primeraLinea = false;
            continue;
        }
        primeraLinea = false;

        try {
            size_t idxLat = 0, idxLon = 0;
            double lat = stod(sLat, &idxLat);
            double lon = stod(sLon, &idxLon);

            if (nombre.empty() || idxLat != sLat.size() || idxLon != sLon.size() ||
                !isfinite(lat) || !isfinite(lon) ||
                lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
                cerr << "Datos no validos en linea " << numLinea << " de " << rutaCSV << "\n";
                return false;
            }

            ciudadesOut.push_back({nombre, lat, lon});
        }
        catch (...) {
            cerr << "Error parseando coordenadas en linea " << numLinea << " de " << rutaCSV << "\n";
            return false;
        }
    }

    if (ciudadesOut.empty()) {
        cerr << "El archivo de ciudades no contiene registros validos: " << rutaCSV << "\n";
        return false;
    }

    return true;
}

static void mostrarVerticeElegido(
    const string& etiqueta,
    const string& nombreCiudad,
    const Grafo& grafo,
    int indice,
    double distanciaSnapKm = -1.0
) {
    const Nodo& nodo = grafo.obtenerNodo(indice);
    cout << etiqueta << " (" << nombreCiudad << "): indice " << indice
         << " | ID OSM " << nodo.idOSM
         << fixed << setprecision(6)
         << " | (" << nodo.latitud << ", " << nodo.longitud << ")";
    if (distanciaSnapKm >= 0.0) {
        cout << setprecision(1)
             << " | ajuste a red: " << (distanciaSnapKm * 1000.0) << " m";
    }
    cout << "\n";
}

static bool pedirCiudadYVertice(
    const Grafo& grafo,
    const FiltroSuperficie& filtro,
    const vector<Ciudad>& ciudades,
    const string& nombrePunto,
    bool requiereSalientes,
    bool requiereEntrantes,
    int& verticeOut
) {
    cout << "\n=== " << nombrePunto << " ===\n";
    for (size_t i = 0; i < ciudades.size(); i++) {
        cout << (i + 1) << ". " << ciudades[i].nombre
             << fixed << setprecision(5)
             << " (" << ciudades[i].latitud << ", " << ciudades[i].longitud << ")\n";
    }
    cout << "Elige una opcion (1-" << ciudades.size() << "): ";

    size_t seleccion = 0;
    if (!(cin >> seleccion) || seleccion < 1 || seleccion > ciudades.size()) {
        cerr << "Seleccion de ciudad no valida.\n";
        return false;
    }

    const Ciudad& ciudad = ciudades[seleccion - 1];
    double snapKm = -1.0;
    verticeOut = buscarVerticeMasCercano(
        grafo, ciudad.latitud, ciudad.longitud,
        filtro, requiereSalientes, requiereEntrantes, snapKm
    );

    if (verticeOut == -1) {
        cerr << "No se encontro un vertice valido para " << ciudad.nombre << ".\n";
        return false;
    }

    mostrarVerticeElegido(nombrePunto + " asignado", ciudad.nombre, grafo, verticeOut, snapKm);
    return true;
}

static bool exportarElegida(
    const Grafo& grafo,
    const vector<Ruta>& lista,
    bool permitirElegir
) {
    if (lista.empty()) {
        return false;
    }

    int eleccion = 1;
    if (permitirElegir && lista.size() > 1) {
        cout << "\nQue ruta quieres exportar al mapa (1-" << lista.size()
             << ", 1 = mejor puntuacion)? ";
        cin >> eleccion;
        if (!cin || eleccion < 1 || static_cast<size_t>(eleccion) > lista.size()) {
            cin.clear();
            cin.ignore(numeric_limits<streamsize>::max(), '\n');
            cout << "Seleccion no valida, se exportara la Ruta 1.\n";
            eleccion = 1;
        }
    }

    const Ruta& seleccionada = lista[eleccion - 1];

    cout << "\n=====================================\n";
    cout << "       RUTA SELECCIONADA\n";
    cout << "=====================================\n";
    mostrarResumenRuta(seleccionada);

    cout << "\nExportando ruta al mapa...\n";
    bool ok = ExportadorHTML::exportarRuta(
        grafo, seleccionada, "exportaciones/ruta.html"
    );
    if (ok) {
        cout << "Abre exportaciones/ruta.html en tu navegador.\n";
    }
    return ok;
}

int main() {
    cout << "=====================================\n";
    cout << "       MURCIA BIKE ROUTES\n";
    cout << "=====================================\n\n";

    vector<Ciudad> ciudades;
    if (!cargarCiudadesCSV("datos/ciudades.csv", ciudades)) {
        return 1;
    }

    Grafo grafo;

    cout << "Cargando vertices...\n";
    if (!CargadorOSM::cargarVertices(
            "datos/procesados/nodos_altitud.csv",
            "datos/procesados/vertices_candidatos.csv",
            grafo)) {
        cerr << "Error al cargar los vertices.\n";
        return 1;
    }

    cout << "Cargando aristas...\n";
    if (!CargadorOSM::cargarAristas(
            "datos/procesados/nodos_altitud.csv",
            "datos/procesados/vias.csv",
            grafo)) {
        cerr << "Error al cargar las aristas.\n";
        return 1;
    }

    cout << "\nGrafo cargado. Vertices: " << grafo.getNodos().size()
         << " | Aristas dirigidas: " << grafo.getNumAristas()
         << " | Tramos fisicos: " << grafo.getNumTramos() << "\n";


    FiltroSuperficie filtro;
    filtro.permitirAsfalto = true;
    filtro.permitirGravel = false;
    filtro.permitirSenda = false;
    filtro.permitirDesconocida = false;
    filtro.incluirSuperficieInferida = true;
    filtro.excluirSinAltitud = false;
    filtro.penalizarSinAltitud = true;

    cout << "\n=== TIPO DE RUTA ===\n";
    cout << "1. Punto A -> Punto B: la mas directa\n";
    cout << "2. Punto A -> Punto B: menos desnivel\n";
    cout << "3. Punto A -> Punto B: equilibrada\n";
    cout << "4. Punto A -> Punto B: ajustada a km y desnivel (o circular si A = B)\n";
    cout << "5. Desde un punto fijo: ruta por km y desnivel (abierta o circular)\n";
    cout << "6. Aleatoria: ruta por km y desnivel (sin origen fijo)\n";
    cout << "Elige una opcion (1-6): ";

    int modo = 0;
    if (!(cin >> modo) || modo < 1 || modo > 6) {
        cerr << "Opcion no valida.\n";
        return 1;
    }

    int origen = -1;
    int destino = -1;

    if (modo >= 1 && modo <= 5) {
        if (!pedirCiudadYVertice(grafo, filtro, ciudades, "Inicio", true, false, origen)) {
            return 1;
        }

        if (modo >= 1 && modo <= 4) {
            if (!pedirCiudadYVertice(grafo, filtro, ciudades, "Destino", false, true, destino)) {
                return 1;
            }
        }
    }

    if (modo >= 1 && modo <= 3) {
        size_t alcanzables = 0;
        if (!verificarConectividadBFS(grafo, origen, destino, filtro, alcanzables)) {
            cout << "\n[BFS] No hay conexion entre inicio y destino con la superficie elegida "
                 << "(nodos alcanzables desde inicio: " << alcanzables << ").\n";
            return 0;
        }

        cout << "\n[BFS] Conectividad confirmada (" << alcanzables
             << " vertices alcanzables con esa superficie).\n";

        CriterioOptimo crit = CriterioOptimo::MAS_DIRECTA;
        string nombreCrit = "Mas directa";
        if (modo == 2) {
            crit = CriterioOptimo::MENOS_DESNIVEL;
            nombreCrit = "Menos desnivel";
        }
        else if (modo == 3) {
            crit = CriterioOptimo::EQUILIBRADA;
            nombreCrit = "Equilibrada";
        }

        Ruta rutaOptima;
        if (!dijkstraCriterio(grafo, origen, destino, filtro, crit, rutaOptima)) {
            cout << "No se encontro ruta entre esos dos puntos.\n";
            return 0;
        }

        mostrarResumenRuta(rutaOptima, "Ruta optima (" + nombreCrit + ")");
        exportarElegida(grafo, {rutaOptima}, false);
        return 0;
    }

    bool esCircularModo5 = false;
    if (modo == 5) {
        cout << "Quieres que vuelva al punto de salida (circular)? (1 = Si, 0 = No, abierta): ";
        int opCirc = 0;
        if (!(cin >> opCirc)) {
            cerr << "Opcion no valida.\n";
            return 1;
        }
        esCircularModo5 = (opCirc == 1);
    }

    double distObj = 0.0;
    double desnObj = 0.0;

    if (modo == 4) {
        cout << "\nDistancia deseada en km (1-150, o 0 si solo quieres fijar el desnivel): ";
    }
    else {
        cout << "\nDistancia deseada en km (maximo 150): ";
    }
    cin >> distObj;

    cout << "Desnivel positivo deseado en metros (0-2000): ";
    cin >> desnObj;

    bool distValida = (modo == 4)
        ? (distObj >= 0.0 && distObj <= DISTANCIA_MAXIMA_RUTA)
        : (distObj > 0.0 && distObj <= DISTANCIA_MAXIMA_RUTA);

    if (!cin || !isfinite(distObj) || !isfinite(desnObj) ||
        !distValida || desnObj < 0.0 || desnObj > DESNIVEL_MAXIMO_RUTA) {
        cerr << "Distancia o desnivel no validos.\n";
        return 1;
    }

    cout << "\nBuscando rutas...\n";
    ResultadoBusqueda res;

    if (modo == 4) {
        res = buscarRutaABConObjetivo(
            grafo, origen, destino, filtro,
            distObj, desnObj, MAX_RUTAS_RESULTADO, 10, 10000000
        );
    }
    else if (modo == 5 && esCircularModo5) {
        res = buscarRutaABConObjetivo(
            grafo, origen, origen, filtro,
            distObj, desnObj, MAX_RUTAS_RESULTADO, 10, 10000000
        );
    }
    else {
        res = buscarRutasPorObjetivo(
            grafo, (modo == 5 ? origen : -1), filtro,
            distObj, desnObj, MAX_RUTAS_RESULTADO, 10, 10000000
        );
    }

    cout << "\n===== DIAGNOSTICO =====\n";
    cout << res.mensaje << "\n";
    if (res.distMinPosible >= 0.0) {
        cout << fixed << setprecision(2)
             << "Minimo real entre esos puntos: " << res.distMinPosible << " km"
             << setprecision(0)
             << " | Desnivel minimo real: " << res.desnivelMinPosible << " m\n";
    }
    cout << "Exploraciones: " << res.exploraciones
         << " | Tiempo: " << fixed << setprecision(3) << res.duracionSegundos << " s\n";
    cout << "=======================\n";

    if (!res.rutas.empty()) {
        mostrarRutas(res.rutas);
        if (modo == 6) {
            Ruta elegida;
            seleccionarRutaAleatoria(res.rutas, elegida);
            exportarElegida(grafo, {elegida}, false);
        }
        else {
            exportarElegida(grafo, res.rutas, true);
        }
    }
    else if (!res.aproximaciones.empty()) {
        cout << "\n--- APROXIMACIONES FACTIBLES MAS CERCANAS ---\n";
        mostrarRutas(res.aproximaciones);
        exportarElegida(grafo, res.aproximaciones, true);
    }
    else {
        cout << "\nNo se pudo obtener ninguna ruta alternativa para exportar.\n";
    }

    return 0;
}