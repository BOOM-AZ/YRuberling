#pragma once

inline float sampleDensity(glm::vec3 p, float planetRadius) {
    float sphereDist = planetRadius - glm::length(p);

    glm::vec3 unitP = p / planetRadius;
    float continents = glm::clamp(glm::perlin(unitP * 1.5f) * 0.5f + 0.5f, 0.0f, 1.0f) * (planetRadius * 0.22f);
    float details    = glm::clamp(glm::perlin(unitP * 4.5f) * 0.5f + 0.5f, 0.0f, 1.0f) * (planetRadius * 0.05f);

    return sphereDist + continents + details;
}

inline glm::vec3 calculateNormal(glm::vec3 p, float planetRadius) {
    float eps = planetRadius * 0.005f;
    float dx = sampleDensity(p + glm::vec3(eps, 0, 0), planetRadius) - sampleDensity(p - glm::vec3(eps, 0, 0), planetRadius);
    float dy = sampleDensity(p + glm::vec3(0, eps, 0), planetRadius) - sampleDensity(p - glm::vec3(0, eps, 0), planetRadius);
    float dz = sampleDensity(p + glm::vec3(0, 0, eps), planetRadius) - sampleDensity(p - glm::vec3(0, 0, eps), planetRadius);
    return glm::normalize(-glm::vec3(dx, dy, dz));
}

inline glm::vec3 vertexInterp(float iso, glm::vec3 p1, glm::vec3 p2, float v1, float v2) {
    if (std::abs(v1 - v2) < 0.00001f) return p1;
    return p1 + ((iso - v1) / (v2 - v1)) * (p2 - p1);
}

inline void emitTri(std::vector<float>& out, glm::vec3 a, glm::vec3 b, glm::vec3 c, float planetRadius) {
    glm::vec3 faceNorm = glm::cross(b - a, c - a);
    glm::vec3 gradNorm = calculateNormal((a + b + c) / 3.0f, planetRadius);
    if (glm::dot(faceNorm, gradNorm) < 0.0f) std::swap(b, c);

    for (glm::vec3 v : {a, b, c}) {
        glm::vec3 n = calculateNormal(v, planetRadius);
        out.insert(out.end(), {v.x, v.y, v.z, n.x, n.y, n.z});
    }
}

inline void polygoniseTet(std::vector<float>& out, const glm::vec3 p[4], const float v[4], float iso, float planetRadius) {
    int idx = 0;
    for (int i = 0; i < 4; ++i)
        if (v[i] < iso) idx |= (1 << i);

    if (idx == 0 || idx == 15) return;

    auto e = [&](int a, int b) { return vertexInterp(iso, p[a], p[b], v[a], v[b]); };

    switch (idx) {
        case 1: case 14: emitTri(out, e(0,1), e(0,2), e(0,3), planetRadius); break;
        case 2: case 13: emitTri(out, e(1,0), e(1,3), e(1,2), planetRadius); break;
        case 4: case 11: emitTri(out, e(2,0), e(2,1), e(2,3), planetRadius); break;
        case 8: case 7:  emitTri(out, e(3,0), e(3,2), e(3,1), planetRadius); break;

        case 3: case 12:
            emitTri(out, e(0,2), e(0,3), e(1,3), planetRadius);
            emitTri(out, e(0,2), e(1,3), e(1,2), planetRadius);
            break;
        case 5: case 10:
            emitTri(out, e(0,1), e(2,3), e(0,3), planetRadius);
            emitTri(out, e(0,1), e(2,1), e(2,3), planetRadius);
            break;
        case 6: case 9:
            emitTri(out, e(1,0), e(1,3), e(2,3), planetRadius);
            emitTri(out, e(1,0), e(2,3), e(2,0), planetRadius);
            break;
    }
}

inline void buildPlanetTerrain(
    std::vector<float>& outVertices,
    float planetRadius = 100.0f,
    int gridSize = 40,
    float isoLevel = 0.0f)
{
    outVertices.clear();
    
    float voxelSize = (planetRadius * 2.7f) / static_cast<float>(gridSize);
    glm::vec3 halfGrid = glm::vec3(gridSize) * 0.5f;

    int n = gridSize + 1;
    std::vector<float> grid(n * n * n);
    auto idx = [&](int x, int y, int z) { return (x * n + y) * n + z; };

    for (int x = 0; x < n; ++x) {
        for (int y = 0; y < n; ++y) {
            for (int z = 0; z < n; ++z) {
                glm::vec3 pos = (glm::vec3(x, y, z) - halfGrid) * voxelSize;
                grid[idx(x, y, z)] = sampleDensity(pos, planetRadius);
            }
        }
    }

    outVertices.reserve(gridSize * gridSize * gridSize * 6);

    const int offsets[8][3] = {
        {0,0,0}, {1,0,0}, {1,0,1}, {0,0,1},
        {0,1,0}, {1,1,0}, {1,1,1}, {0,1,1}
    };
    const int tets[6][4] = {
        {0, 1, 2, 6}, {0, 2, 3, 6}, {0, 3, 7, 6},
        {0, 7, 4, 6}, {0, 4, 5, 6}, {0, 5, 1, 6}
    };

    for (int x = 0; x < gridSize; ++x) {
        for (int y = 0; y < gridSize; ++y) {
            for (int z = 0; z < gridSize; ++z) {
                glm::vec3 cp[8];
                float cv[8];
                bool hasNeg = false, hasPos = false;

                for (int i = 0; i < 8; ++i) {
                    int gx = x + offsets[i][0], gy = y + offsets[i][1], gz = z + offsets[i][2];
                    cp[i] = (glm::vec3(gx, gy, gz) - halfGrid) * voxelSize;
                    cv[i] = grid[idx(gx, gy, gz)];
                    if (cv[i] < isoLevel) hasNeg = true; else hasPos = true;
                }

                if (!hasNeg || !hasPos) continue;

                for (int t = 0; t < 6; ++t) {
                    glm::vec3 tp[4] = { cp[tets[t][0]], cp[tets[t][1]], cp[tets[t][2]], cp[tets[t][3]] };
                    float tv[4]     = { cv[tets[t][0]], cv[tets[t][1]], cv[tets[t][2]], cv[tets[t][3]] };
                    polygoniseTet(outVertices, tp, tv, isoLevel, planetRadius);
                }
            }
        }
    }
}