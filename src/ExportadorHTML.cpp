#include "../include/ExportadorHTML.h"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

// ============================================================
// ANADIR UN PUNTO GEOGRAFICO SIN DUPLICAR EL ANTERIOR
// ============================================================

static void agregarPunto(
    std::vector<std::pair<double, double>>& coordenadas,
    double latitud,
    double longitud
) {
    if (!std::isfinite(latitud) || !std::isfinite(longitud)) {
        return;
    }

    if (latitud < -90.0 || latitud > 90.0 ||
        longitud < -180.0 || longitud > 180.0) {
        return;
    }

    if (!coordenadas.empty()) {
        const std::pair<double, double>& ultimo = coordenadas.back();

        if (std::fabs(ultimo.first - latitud) < 1e-7 &&
            std::fabs(ultimo.second - longitud) < 1e-7) {
            return;
        }
    }

    coordenadas.push_back({latitud, longitud});
}

// ============================================================
// EXPORTAR RUTA A HTML
// ============================================================

bool ExportadorHTML::exportarRuta(
    const Grafo& grafo,
    const Ruta& ruta,
    const std::string& archivoSalida
) {
    if (ruta.recorrido.size() < 2) {
        std::cerr << "La ruta no contiene suficientes vertices." << std::endl;
        return false;
    }

    if (ruta.tramos.size() != ruta.recorrido.size() - 1) {
        std::cerr << "La ruta no tiene un tramo por cada pareja "
                  << "de vertices consecutivos." << std::endl;
        return false;
    }

    const std::vector<std::vector<Arista>>& adyacencia = grafo.getAdyacencia();
    const int numNodos = static_cast<int>(grafo.getNodos().size());
    const int numAdy = static_cast<int>(adyacencia.size());

    std::vector<std::pair<double, double>> coordenadas;
    coordenadas.reserve(ruta.tramos.size() * 4);

    // Reconstruir la geometria de cada tramo.
    for (size_t i = 0; i < ruta.tramos.size(); i++) {
        int origen = ruta.recorrido[i];
        int destino = ruta.recorrido[i + 1];
        int idTramo = ruta.tramos[i];

        if (origen < 0 || origen >= numAdy || origen >= numNodos) {
            std::cerr << "Vertice de origen no valido." << std::endl;
            return false;
        }

        if (destino < 0 || destino >= numAdy || destino >= numNodos) {
            std::cerr << "Vertice de destino no valido." << std::endl;
            return false;
        }

        // Buscar la arista que conecta ambos vertices
        // y pertenece al tramo correspondiente.
        const Arista* aristaEncontrada = nullptr;

        for (const Arista& arista : adyacencia[origen]) {
            if (arista.destino == destino && arista.idTramo == idTramo) {
                aristaEncontrada = &arista;
                break;
            }
        }

        if (aristaEncontrada == nullptr) {
            std::cerr << "No se encuentra el tramo "
                      << idTramo << " entre los vertices "
                      << origen << " y " << destino << "."
                      << std::endl;
            return false;
        }

        const size_t puntosAntes = coordenadas.size();

        // Anadir los puntos de la geometria de la arista.
        for (const PuntoGeografico& punto : aristaEncontrada->geometria) {
            agregarPunto(coordenadas, punto.latitud, punto.longitud);
        }

        // Si la arista no tiene geometria suficiente o valida, usar los vertices.
        if (aristaEncontrada->geometria.size() < 2 ||
            coordenadas.size() == puntosAntes) {
            const Nodo& nodoOrigen = grafo.obtenerNodo(origen);
            const Nodo& nodoDestino = grafo.obtenerNodo(destino);

            agregarPunto(coordenadas, nodoOrigen.latitud, nodoOrigen.longitud);
            agregarPunto(coordenadas, nodoDestino.latitud, nodoDestino.longitud);
        }
    }

    if (coordenadas.size() < 2) {
        std::cerr << "No se ha podido reconstruir "
                  << "la geometria de la ruta." << std::endl;
        return false;
    }

    // Evitar escribir nan/inf en JavaScript.
    const double distanciaSegura =
        std::isfinite(ruta.distanciaTotal) ? ruta.distanciaTotal : 0.0;
    const double desnivelSeguro =
        std::isfinite(ruta.desnivelTotal) ? ruta.desnivelTotal : 0.0;

    // Crear el archivo HTML.
    std::ofstream archivo(archivoSalida);
    if (!archivo.is_open()) {
        std::cerr << "No se puede crear el archivo: "
                  << archivoSalida << std::endl;
        return false;
    }

    archivo << R"HTML(<!DOCTYPE html>
<html lang="es">

<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Murcia Bike Routes - Ruta ciclista</title>
    <link rel="stylesheet" href="https://unpkg.com/leaflet@1.9.4/dist/leaflet.css">
    <style>
        * {
            box-sizing: border-box;
        }

        body {
            margin: 0;
            font-family: Arial, sans-serif;
            background: #f3f5f8;
            color: #202938;
        }

        header {
            background: #173b63;
            color: white;
            padding: 22px;
            text-align: center;
        }

        header h1 {
            margin: 0;
            font-size: 25px;
        }

        header p {
            margin: 8px 0 0;
            color: #d7e5f3;
        }

        .contenedor {
            max-width: 1250px;
            margin: 25px auto;
            padding: 0 18px;
        }

        .panel {
            display: grid;
            grid-template-columns: 1fr 1fr;
            gap: 18px;
            margin-bottom: 20px;
        }

        .dato {
            background: white;
            padding: 20px;
            border-radius: 12px;
            box-shadow: 0 2px 8px #00000012;
        }

        .dato h2 {
            margin: 0 0 8px;
            color: #637083;
            font-size: 14px;
            font-weight: normal;
        }

        .dato p {
            margin: 0;
            font-size: 28px;
            font-weight: bold;
            color: #173b63;
        }

        #mapa {
            width: 100%;
            height: 650px;
            border-radius: 12px;
            box-shadow: 0 2px 10px #00000020;
        }

        .boton {
            display: block;
            margin: 15px 0;
            padding: 11px 18px;
            border: none;
            border-radius: 8px;
            background: #1769aa;
            color: white;
            cursor: pointer;
            font-size: 14px;
        }

        .boton:hover {
            background: #105487;
        }

        footer {
            text-align: center;
            color: #687588;
            padding: 22px;
            font-size: 13px;
        }

        @media (max-width: 650px) {
            .panel {
                grid-template-columns: 1fr;
            }

            #mapa {
                height: 480px;
            }
        }
    </style>
</head>

<body>

<header>
    <h1>Murcia Bike Routes</h1>
    <p>Visualización de ruta ciclista</p>
</header>

<div class="contenedor">
    <div class="panel">
        <div class="dato">
            <h2>Distancia total</h2>
            <p id="distancia"></p>
        </div>

        <div class="dato">
            <h2>Desnivel positivo</h2>
            <p id="desnivel"></p>
        </div>
    </div>

    <button class="boton" onclick="ajustarRuta()">
        Ajustar mapa a la ruta
    </button>

    <div id="mapa"></div>
</div>

<footer>
    Murcia Bike Routes · Proyecto de Teoría de Grafos
    <br>
    Datos viales © OpenStreetMap contributors · Mapa base © Esri
</footer>

<script src="https://unpkg.com/leaflet@1.9.4/dist/leaflet.js"></script>
<script>
)HTML";

    // ========================================================
    // EXPORTAR LAS COORDENADAS DE C++ A JAVASCRIPT
    // ========================================================

    archivo << std::fixed << std::setprecision(8);
    archivo << "\nconst coordenadasRuta = [\n";

    for (size_t i = 0; i < coordenadas.size(); i++) {
        archivo << "    ["
                << coordenadas[i].first << ", "
                << coordenadas[i].second << "]";
        if (i + 1 < coordenadas.size()) {
            archivo << ",";
        }
        archivo << "\n";
    }

    archivo << "];\n";

    // Exportar distancia y desnivel.
    archivo << std::setprecision(4)
            << "\nconst distanciaTotal = " << distanciaSegura << ";\n";
    archivo << std::setprecision(2)
            << "const desnivelTotal = " << desnivelSeguro << ";\n";

    // ========================================================
    // JAVASCRIPT: CREAR MAPA Y DIBUJAR RUTA
    // ========================================================

    archivo << R"HTML(
// Mostrar distancia y desnivel.
document.getElementById("distancia").textContent =
    distanciaTotal.toFixed(2) + " km";

document.getElementById("desnivel").textContent =
    desnivelTotal.toFixed(0) + " m";

// Crear el mapa.
const mapa = L.map("mapa");

// Cargar cartografia de Esri World Street Map.
L.tileLayer(
    "https://server.arcgisonline.com/ArcGIS/rest/services/World_Street_Map/MapServer/tile/{z}/{y}/{x}",
    {
        attribution: "Tiles &copy; Esri",
        maxZoom: 19
    }
).addTo(mapa);

// Dibujar la ruta en azul.
const ruta = L.polyline(
    coordenadasRuta,
    {
        color: "#1769ff",
        weight: 5,
        opacity: 0.9
    }
).addTo(mapa);

// Marcar inicio y final (un solo marcador si la ruta es circular).
const pInicio = coordenadasRuta[0];
const pFin = coordenadasRuta[coordenadasRuta.length - 1];
const esCircular = Math.abs(pInicio[0] - pFin[0]) < 1e-5 &&
                   Math.abs(pInicio[1] - pFin[1]) < 1e-5;

if (esCircular) {
    L.marker(pInicio)
        .addTo(mapa)
        .bindPopup("Inicio / Fin de la ruta");
} else {
    L.marker(pInicio)
        .addTo(mapa)
        .bindPopup("Inicio de la ruta");

    L.marker(pFin)
        .addTo(mapa)
        .bindPopup("Final de la ruta");
}

// Ajustar el mapa para mostrar todo el recorrido.
function ajustarRuta() {
    mapa.fitBounds(ruta.getBounds(), {
        padding: [30, 30]
    });
}

// Mostrar toda la ruta al abrir el HTML.
ajustarRuta();
</script>

</body>
</html>
)HTML";

    archivo.flush();
    if (!archivo) {
        std::cerr << "Error al escribir el archivo: "
                  << archivoSalida << std::endl;
        return false;
    }
    archivo.close();

    std::cout << "\nArchivo HTML generado correctamente: "
              << archivoSalida << std::endl;
    std::cout << "Puntos geograficos exportados: "
              << coordenadas.size() << std::endl;

    return true;
}