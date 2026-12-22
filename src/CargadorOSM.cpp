#include "../include/CargadorOSM.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <unordered_set>
#include <unordered_map>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <cctype>

using namespace std;

// ============================================================
// FUNCIONES AUXILIARES
// ============================================================

static string recortarYMinusculas(const string& texto) {
    size_t inicio = 0;
    while (inicio < texto.size() &&
           isspace(static_cast<unsigned char>(texto[inicio]))) {
        inicio++;
    }

    size_t fin = texto.size();
    while (fin > inicio &&
           isspace(static_cast<unsigned char>(texto[fin - 1]))) {
        fin--;
    }

    string limpio = texto.substr(inicio, fin - inicio);
    for (char& c : limpio) {
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    }
    return limpio;
}

// Lee una linea CSV respetando campos entrecomillados y quitando \r final.
vector<string> separarCSV(const string& lineaOriginal) {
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
            }
            else {
                entreComillas = !entreComillas;
            }
        }
        else if (c == ',' && !entreComillas) {
            campos.push_back(campo);
            campo.clear();
        }
        else {
            campo += c;
        }
    }

    campos.push_back(campo);
    return campos;
}

// Extrae los ID OSM de la lista JSON de una via.
vector<long long> extraerIDs(const string& texto) {
    vector<long long> ids;
    string numero;

    for (char c : texto) {
        if (c >= '0' && c <= '9') {
            numero += c;
        }
        else if (!numero.empty()) {
            try {
                ids.push_back(stoll(numero));
            }
            catch (...) {
                // Ignorar token no convertible.
            }
            numero.clear();
        }
    }

    if (!numero.empty()) {
        try {
            ids.push_back(stoll(numero));
        }
        catch (...) {
            // Ignorar token no convertible.
        }
    }

    return ids;
}

// Calcula la distancia usando Haversine (en km).
double calcularDistancia(
    double lat1,
    double lon1,
    double lat2,
    double lon2
) {
    const double PI = 3.14159265358979323846;
    const double RADIO_TIERRA = 6371.0088;

    double radLat1 = lat1 * PI / 180.0;
    double radLat2 = lat2 * PI / 180.0;

    double diferenciaLat = (lat2 - lat1) * PI / 180.0;
    double diferenciaLon = (lon2 - lon1) * PI / 180.0;

    double a =
        sin(diferenciaLat / 2.0) * sin(diferenciaLat / 2.0) +
        cos(radLat1) * cos(radLat2) *
        sin(diferenciaLon / 2.0) * sin(diferenciaLon / 2.0);

    a = max(0.0, min(1.0, a));
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));

    return RADIO_TIERRA * c;
}

bool esTransitableEnBicicleta(
    const string& bicycle,
    const string& access,
    const string& highway
) {
    if (highway == "motorway" || highway == "motorway_link" ||
        highway == "steps" || highway == "construction" ||
        highway == "proposed" || highway == "corridor" ||
        highway == "raceway") {
        return false;
    }

    if (bicycle == "no" || bicycle == "private" || bicycle == "dismount") {
        return false;
    }

    if (bicycle == "yes" || bicycle == "designated" || bicycle == "permissive") {
        return true;
    }

    if (access == "no" || access == "private" || access == "customers" ||
        access == "agricultural" || access == "forestry" ||
        access == "delivery" || access == "restricted") {
        return false;
    }

    // Evitar aceras y calles peatonales salvo permiso ciclista explicito
    if (highway == "footway" || highway == "pedestrian") {
        return false;
    }

    return true;
}

// Clasifica la jerarquia vial para priorizar carreteras tranquilas y ciclistas.
static TipoVia clasificarTipoVia(
    const string& highway,
    const string& bicycle,
    bool& viaCiclista
) {
    viaCiclista = (highway == "cycleway" || bicycle == "designated");

    if (highway == "cycleway") {
        return TipoVia::CYCLEWAY;
    }
    if (highway == "trunk" || highway == "trunk_link") {
        return TipoVia::TRUNK;
    }
    if (highway == "primary" || highway == "primary_link") {
        return TipoVia::PRIMARIA;
    }
    if (viaCiclista) {
        return TipoVia::CYCLEWAY;
    }
    if (highway == "tertiary" || highway == "tertiary_link" ||
        highway == "unclassified" || highway == "road") {
        return TipoVia::TERCIARIA_RURAL;
    }
    if (highway == "secondary" || highway == "secondary_link") {
        return TipoVia::SECUNDARIA;
    }
    if (highway == "track" || highway == "path" || highway == "bridleway") {
        return TipoVia::PISTA_SENDA;
    }
    if (highway == "residential" || highway == "living_street" ||
        highway == "service" || highway == "pedestrian" ||
        highway == "footway") {
        return TipoVia::URBANA;
    }

    return TipoVia::OTRA;
}

// Clasifica la superficie a partir de 'surface' (prioritario) y 'highway' (respaldo).
TipoSuperficie clasificarSuperficie(
    const string& surfaceOriginal,
    const string& highway,
    bool& esExplicita
) {
    string surface = surfaceOriginal;
    size_t posPuntoComa = surface.find(';');
    if (posPuntoComa != string::npos) {
        surface = surface.substr(0, posPuntoComa);
    }
    surface = recortarYMinusculas(surface);

    if (!surface.empty()) {
        if (surface == "asphalt" || surface == "paved" ||
            surface == "concrete" || surface == "concrete:plates" ||
            surface == "concrete:lanes" || surface == "paving_stones" ||
            surface == "sett" || surface == "cobblestone" ||
            surface == "chipseal" || surface == "tarmac" ||
            surface == "metal" || surface == "wood") {
            esExplicita = true;
            return TipoSuperficie::ASFALTO;
        }

        if (surface == "gravel" || surface == "fine_gravel" ||
            surface == "compacted" || surface == "pebblestone" ||
            surface == "woodchips" || surface == "grass_paver" ||
            surface == "sand" || surface == "mud") {
            esExplicita = true;
            return TipoSuperficie::GRAVEL_PISTA;
        }

        if (surface == "unpaved" || surface == "dirt" ||
            surface == "earth" || surface == "ground") {
            esExplicita = true;
            if (highway == "path" || highway == "bridleway" || highway == "footway") {
                return TipoSuperficie::SENDA_MTB;
            }
            return TipoSuperficie::GRAVEL_PISTA;
        }

        if (surface == "rock" || surface == "scree" || surface == "grass" ||
            surface == "clay" || surface == "stone" || surface == "roots" ||
            surface == "stepping_stones") {
            esExplicita = true;
            return TipoSuperficie::SENDA_MTB;
        }
    }

    // Sin etiqueta surface reconocida: inferir a partir de highway.
    esExplicita = false;

    if (highway == "trunk" || highway == "trunk_link" ||
        highway == "primary" || highway == "primary_link" ||
        highway == "secondary" || highway == "secondary_link" ||
        highway == "tertiary" || highway == "tertiary_link" ||
        highway == "unclassified" || highway == "residential" ||
        highway == "living_street" || highway == "service" ||
        highway == "road" || highway == "cycleway" ||
        highway == "pedestrian") {
        return TipoSuperficie::ASFALTO;
    }

    if (highway == "track") {
        return TipoSuperficie::GRAVEL_PISTA;
    }

    if (highway == "path" || highway == "bridleway" || highway == "footway") {
        return TipoSuperficie::SENDA_MTB;
    }

    return TipoSuperficie::DESCONOCIDA;
}

//  1: sentido de la via OSM | -1: contrario | 0: ambos sentidos
int obtenerSentidoBicicleta(
    const string& oneway,
    const string& onewayBicycle
) {
    string sentido = onewayBicycle.empty() ? oneway : onewayBicycle;

    if (sentido == "yes" || sentido == "1" || sentido == "true") {
        return 1;
    }
    if (sentido == "-1") {
        return -1;
    }
    return 0;
}

// Calcula el desnivel positivo acumulado.
double calcularDesnivelPositivo(
    const vector<PuntoGeografico>& geometria
) {
    double desnivel = 0.0;

    for (size_t i = 1; i < geometria.size(); i++) {
        const PuntoGeografico& anterior = geometria[i - 1];
        const PuntoGeografico& actual = geometria[i];

        if (!anterior.altitudConocida || !actual.altitudConocida) {
            continue;
        }

        double diferencia = actual.altitud - anterior.altitud;
        if (diferencia > 0.0) {
            desnivel += diferencia;
        }
    }

    return desnivel;
}

// Devuelve la calidad altimetrica y actualiza contadores.
CalidadAltimetrica clasificarCoberturaAltimetrica(
    const vector<PuntoGeografico>& geometria,
    size_t& completas,
    size_t& parciales,
    size_t& sinAltitud
) {
    bool tieneConocidos = false;
    bool tieneDesconocidos = false;

    for (const PuntoGeografico& punto : geometria) {
        if (punto.altitudConocida) {
            tieneConocidos = true;
        }
        else {
            tieneDesconocidos = true;
        }
    }

    if (tieneConocidos && tieneDesconocidos) {
        parciales++;
        return CalidadAltimetrica::PARCIAL;
    }
    if (tieneConocidos) {
        completas++;
        return CalidadAltimetrica::COMPLETA;
    }
    sinAltitud++;
    return CalidadAltimetrica::SIN_ALTITUD;
}

// ============================================================
// CARGA DE VERTICES
// ============================================================

bool CargadorOSM::cargarVertices(
    const string& archivoAltitudes,
    const string& archivoVertices,
    Grafo& grafo
) {
    ifstream ficheroVertices(archivoVertices);
    if (!ficheroVertices.is_open()) {
        cerr << "Error abriendo " << archivoVertices << endl;
        return false;
    }

    unordered_set<long long> candidatos;
    string linea;
    getline(ficheroVertices, linea);

    while (getline(ficheroVertices, linea)) {
        if (linea.empty()) continue;

        vector<string> campos = separarCSV(linea);
        try {
            if (campos.empty() || campos[0].empty()) continue;
            candidatos.insert(stoll(campos[0]));
        }
        catch (...) {
            cerr << "Error leyendo candidato: " << linea << endl;
            return false;
        }
    }
    ficheroVertices.close();

    cout << "Candidatos identificados: " << candidatos.size() << endl;

    ifstream ficheroAltitudes(archivoAltitudes);
    if (!ficheroAltitudes.is_open()) {
        cerr << "Error abriendo " << archivoAltitudes << endl;
        return false;
    }

    getline(ficheroAltitudes, linea);

    size_t verticesCargados = 0;
    size_t altitudesConocidas = 0;
    size_t altitudesDesconocidas = 0;

    while (getline(ficheroAltitudes, linea)) {
        if (linea.empty()) continue;

        vector<string> campos = separarCSV(linea);
        try {
            if (campos.size() < 5) {
                cerr << "Formato incorrecto en nodo: " << linea << endl;
                return false;
            }

            long long id = stoll(campos[0]);
            if (candidatos.find(id) == candidatos.end()) continue;

            double latitud = stod(campos[1]);
            double longitud = stod(campos[2]);
            double altitud = stod(campos[3]);
            bool altitudConocida = (recortarYMinusculas(campos[4]) == "1");

            Nodo nodo = {id, "", latitud, longitud, altitud, altitudConocida};
            if (grafo.agregarNodo(nodo) == -1) {
                cerr << "ID OSM duplicado: " << id << endl;
                return false;
            }

            verticesCargados++;
            if (altitudConocida) altitudesConocidas++;
            else altitudesDesconocidas++;
        }
        catch (...) {
            cerr << "Error procesando nodo: " << linea << endl;
            return false;
        }
    }
    ficheroAltitudes.close();

    cout << "Vertices cargados: " << verticesCargados << endl;
    cout << "Vertices con altitud conocida: " << altitudesConocidas << endl;
    cout << "Vertices sin altitud conocida: " << altitudesDesconocidas << endl;

    if (verticesCargados != candidatos.size()) {
        cerr << "No coinciden los candidatos y los vertices." << endl;
        return false;
    }

    return true;
}

// ============================================================
// CARGA DE ARISTAS
// ============================================================

bool CargadorOSM::cargarAristas(
    const string& archivoAltitudes,
    const string& archivoVias,
    Grafo& grafo
) {
    ifstream ficheroAltitudes(archivoAltitudes);
    if (!ficheroAltitudes.is_open()) {
        cerr << "Error abriendo " << archivoAltitudes << endl;
        return false;
    }

    unordered_map<long long, PuntoGeografico> coordenadas;
    string linea;
    getline(ficheroAltitudes, linea);

    size_t puntosConAltitud = 0;
    size_t puntosSinAltitud = 0;

    while (getline(ficheroAltitudes, linea)) {
        if (linea.empty()) continue;

        vector<string> campos = separarCSV(linea);
        try {
            if (campos.size() < 5) {
                cerr << "Formato incorrecto en nodo: " << linea << endl;
                return false;
            }

            long long id = stoll(campos[0]);
            PuntoGeografico punto;
            punto.idOSM = id;
            punto.latitud = stod(campos[1]);
            punto.longitud = stod(campos[2]);
            punto.altitud = stod(campos[3]);
            punto.altitudConocida = (recortarYMinusculas(campos[4]) == "1");

            coordenadas.emplace(id, punto);
            if (punto.altitudConocida) puntosConAltitud++;
            else puntosSinAltitud++;
        }
        catch (...) {
            cerr << "Error leyendo nodo: " << linea << endl;
            return false;
        }
    }
    ficheroAltitudes.close();

    cout << "\n===== DATOS ALTIMETRICOS =====" << endl;
    cout << "Coordenadas disponibles: " << coordenadas.size() << endl;
    cout << "Puntos con altitud conocida: " << puntosConAltitud << endl;
    cout << "Puntos sin altitud conocida: " << puntosSinAltitud << endl;

    ifstream ficheroVias(archivoVias);
    if (!ficheroVias.is_open()) {
        cerr << "Error abriendo " << archivoVias << endl;
        return false;
    }

    getline(ficheroVias, linea);

    size_t viasProcesadas = 0;
    size_t viasDescartadas = 0;
    size_t aristasCreadas = 0;

    size_t aristasConAltitudCompleta = 0;
    size_t aristasConAltitudParcial = 0;
    size_t aristasSinAltitud = 0;

    size_t aristasAsfalto = 0;
    size_t aristasGravel = 0;
    size_t aristasSenda = 0;
    size_t aristasDesconocida = 0;
    size_t aristasSuperficieExplicita = 0;

    size_t viaCycleway = 0;
    size_t viaTerciaria = 0;
    size_t viaSecundaria = 0;
    size_t viaPista = 0;
    size_t viaUrbana = 0;
    size_t viaPrimaria = 0;
    size_t viaTrunk = 0;
    size_t viaOtra = 0;

    while (getline(ficheroVias, linea)) {
        if (linea.empty()) continue;

        vector<string> campos = separarCSV(linea);
        if (campos.size() < 12) {
            cerr << "Formato incorrecto en una via." << endl;
            return false;
        }

        // id,highway,oneway,oneway_bicycle,bicycle,access,surface,bridge,tunnel,layer,name,nodos
        string highway = recortarYMinusculas(campos[1]);
        string oneway = recortarYMinusculas(campos[2]);
        string onewayBicycle = recortarYMinusculas(campos[3]);
        string bicycle = recortarYMinusculas(campos[4]);
        string access = recortarYMinusculas(campos[5]);
        string surface = campos[6];

        if (!esTransitableEnBicicleta(bicycle, access, highway)) {
            viasDescartadas++;
            continue;
        }

        vector<long long> ids = extraerIDs(campos[11]);
        if (ids.size() < 2) {
            viasDescartadas++;
            continue;
        }

        vector<size_t> posicionesVertices;
        for (size_t i = 0; i < ids.size(); i++) {
            if (grafo.indiceNodoOSM(ids[i]) != -1) {
                posicionesVertices.push_back(i);
            }
        }

        if (posicionesVertices.size() < 2) {
            viasDescartadas++;
            continue;
        }

        bool superficieExplicita = false;
        TipoSuperficie superficie = clasificarSuperficie(
            surface,
            highway,
            superficieExplicita
        );

        bool viaCiclista = false;
        TipoVia tipoVia = clasificarTipoVia(highway, bicycle, viaCiclista);

        int sentido = obtenerSentidoBicicleta(oneway, onewayBicycle);

        auto registrarEstadisticas = [&](size_t cantidad) {
            if (superficie == TipoSuperficie::ASFALTO) aristasAsfalto += cantidad;
            else if (superficie == TipoSuperficie::GRAVEL_PISTA) aristasGravel += cantidad;
            else if (superficie == TipoSuperficie::SENDA_MTB) aristasSenda += cantidad;
            else aristasDesconocida += cantidad;

            if (superficieExplicita) aristasSuperficieExplicita += cantidad;

            if (tipoVia == TipoVia::CYCLEWAY) viaCycleway += cantidad;
            else if (tipoVia == TipoVia::TERCIARIA_RURAL) viaTerciaria += cantidad;
            else if (tipoVia == TipoVia::SECUNDARIA) viaSecundaria += cantidad;
            else if (tipoVia == TipoVia::PISTA_SENDA) viaPista += cantidad;
            else if (tipoVia == TipoVia::URBANA) viaUrbana += cantidad;
            else if (tipoVia == TipoVia::PRIMARIA) viaPrimaria += cantidad;
            else if (tipoVia == TipoVia::TRUNK) viaTrunk += cantidad;
            else viaOtra += cantidad;
        };

        for (size_t i = 0; i + 1 < posicionesVertices.size(); i++) {
            size_t inicio = posicionesVertices[i];
            size_t fin = posicionesVertices[i + 1];

            int origen = grafo.indiceNodoOSM(ids[inicio]);
            int destino = grafo.indiceNodoOSM(ids[fin]);

            if (origen == -1 || destino == -1 || origen == destino) {
                continue;
            }

            vector<PuntoGeografico> geometria;
            bool geometriaValida = true;

            for (size_t j = inicio; j <= fin; j++) {
                auto it = coordenadas.find(ids[j]);
                if (it == coordenadas.end()) {
                    geometriaValida = false;
                    break;
                }
                geometria.push_back(it->second);
            }

            if (!geometriaValida || geometria.size() < 2) {
                continue;
            }

            double distancia = 0.0;
            for (size_t j = 0; j + 1 < geometria.size(); j++) {
                distancia += calcularDistancia(
                    geometria[j].latitud,
                    geometria[j].longitud,
                    geometria[j + 1].latitud,
                    geometria[j + 1].longitud
                );
            }

            vector<PuntoGeografico> geometriaInversa = geometria;
            reverse(geometriaInversa.begin(), geometriaInversa.end());

            double desnivelIda = calcularDesnivelPositivo(geometria);
            double desnivelVuelta = calcularDesnivelPositivo(geometriaInversa);

            if (sentido == 0) {
                CalidadAltimetrica calIda = clasificarCoberturaAltimetrica(
                    geometria, aristasConAltitudCompleta,
                    aristasConAltitudParcial, aristasSinAltitud
                );
                clasificarCoberturaAltimetrica(
                    geometriaInversa, aristasConAltitudCompleta,
                    aristasConAltitudParcial, aristasSinAltitud
                );

                grafo.agregarTramoBidireccional(
                    origen, destino, distancia,
                    desnivelIda, desnivelVuelta,
                    geometria, geometriaInversa,
                    superficie, superficieExplicita, calIda,
                    tipoVia, viaCiclista
                );

                aristasCreadas += 2;
                registrarEstadisticas(2);
            }
            else if (sentido == 1) {
                CalidadAltimetrica cal = clasificarCoberturaAltimetrica(
                    geometria, aristasConAltitudCompleta,
                    aristasConAltitudParcial, aristasSinAltitud
                );

                grafo.agregarArista(
                    origen, destino, distancia, desnivelIda,
                    geometria, superficie, superficieExplicita, cal,
                    tipoVia, viaCiclista
                );

                aristasCreadas++;
                registrarEstadisticas(1);
            }
            else if (sentido == -1) {
                CalidadAltimetrica cal = clasificarCoberturaAltimetrica(
                    geometriaInversa, aristasConAltitudCompleta,
                    aristasConAltitudParcial, aristasSinAltitud
                );

                grafo.agregarArista(
                    destino, origen, distancia, desnivelVuelta,
                    geometriaInversa, superficie, superficieExplicita, cal,
                    tipoVia, viaCiclista
                );

                aristasCreadas++;
                registrarEstadisticas(1);
            }
        }

        viasProcesadas++;
    }
    ficheroVias.close();

    cout << "\n=====================================" << endl;
    cout << "CONSTRUCCION DE ARISTAS FINALIZADA" << endl;
    cout << "=====================================" << endl;
    cout << "Vias procesadas: " << viasProcesadas << endl;
    cout << "Vias descartadas: " << viasDescartadas << endl;
    cout << "Aristas creadas: " << aristasCreadas << endl;

    cout << "\n===== SUPERFICIES (ARISTAS DIRIGIDAS) =====" << endl;
    cout << "Asfalto / pavimentado: " << aristasAsfalto << endl;
    cout << "Gravel / pista: " << aristasGravel << endl;
    cout << "Senda / MTB: " << aristasSenda << endl;
    cout << "Desconocida: " << aristasDesconocida << endl;
    cout << "Con etiqueta 'surface' explicita en OSM: "
        << aristasSuperficieExplicita << endl;

    cout << "\n===== TIPOS DE VIA (ARISTAS DIRIGIDAS) =====" << endl;
    cout << "Carril bici / designated: " << viaCycleway << endl;
    cout << "Terciaria / rural: " << viaTerciaria << endl;
    cout << "Secundaria: " << viaSecundaria << endl;
    cout << "Pista / senda: " << viaPista << endl;
    cout << "Urbana (residencial/servicio): " << viaUrbana << endl;
    cout << "Primaria (alto trafico): " << viaPrimaria << endl;
    cout << "Trunk (via rapida): " << viaTrunk << endl;
    cout << "Otra: " << viaOtra << endl;

    cout << "\n===== COBERTURA ALTIMETRICA =====" << endl;
    cout << "Completas: " << aristasConAltitudCompleta << endl;
    cout << "Parciales: " << aristasConAltitudParcial << endl;
    cout << "Sin altitud conocida: " << aristasSinAltitud << endl;

    return true;
}