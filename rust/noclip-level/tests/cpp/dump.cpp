// The C++ side of the parity test: prints the same lines as `noclip-level-dump` (src/bin/dump.rs) for tests/cases.txt.
#include "../../../../Gem/Source/Level/Level0Layout.h"
#include <cstdio>
#include <cinttypes>
#include <fstream>
#include <sstream>
#include <string>

using namespace NoclipProtocol::Level0;

static void B(const char* t, const Box& b) { std::printf("%s %.4f %.4f %.4f %.4f %.4f %.4f\n", t, b.m_cx, b.m_cy, b.m_cz, b.m_sx, b.m_sy, b.m_sz); }
static void P(const char* t, const Point& p) { std::printf("%s %.4f %.4f %.4f\n", t, p.m_x, p.m_y, p.m_z); }

int main(int argc, char** argv)
{
    std::ifstream in(argc > 1 ? argv[1] : "tests/cases.txt");
    std::string line;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ss(line);
        unsigned long long seed; int style, catalog, layoutKind, light;
        ss >> seed >> style >> catalog >> layoutKind >> light;
        Settings s; s.m_seed = seed;
        if (catalog >= 0) ApplyCatalog(s, catalog, layoutKind, light); else { s.m_style = style; ApplyStyle(s); }
        std::printf("case %" PRIu64 " %d %d %d %d\n", (uint64_t)seed, style, catalog, layoutKind, light);
        P("spawn", SpawnPoint(s));
        for (int i = -3; i <= 3; ++i) std::printf("dark %.4f\n", DarkZoneValue(s, i * 5, -i * 3 + 1));
        const float pts[4][2] = { { 2.0f, 2.0f }, { -7.5f, 13.0f }, { 31.0f, -18.0f }, { 10.0f, 6.0f } };
        for (auto& q : pts) std::printf("yaw %.4f\n", OpenestYaw(s, q[0], q[1]));
        for (int shift : { 0, 3 })
            for (int cx = -2; cx <= 2; ++cx)
                for (int cy = -2; cy <= 2; ++cy)
                {
                    const ChunkLayout l = GenerateChunk(s, cx, cy, shift);
                    std::printf("chunk %d %d %d slabs %d\n", cx, cy, shift, l.m_hasSlabs ? 1 : 0);
                    B("floor", l.m_floor); B("ceiling", l.m_ceiling);
                    for (auto& b : l.m_walls) B("wall", b);
                    for (auto& b : l.m_pillars) B("pillar", b);
                    for (auto& b : l.m_props) B("prop", b);
                    for (auto& b : l.m_floorParts) B("floorpart", b);
                    for (auto& b : l.m_frames) B("frame", b);
                    for (auto& b : l.m_voids) B("void", b);
                    for (auto& b : l.m_screens) B("screen", b);
                    for (auto& x : l.m_lights) std::printf("light %.4f %.4f %.4f %d\n", x.m_position.m_x, x.m_position.m_y, x.m_position.m_z, (int)x.m_state);
                    for (auto& d : l.m_decals) std::printf("decal %.4f %.4f %.4f %.4f %d\n", d.m_position.m_x, d.m_position.m_y, d.m_yawRadians, d.m_size, (int)d.m_type);
                    for (auto& p : l.m_noclipSpots) P("noclip", p);
                    for (auto& e : l.m_exits) std::printf("exit %.4f %.4f %.4f %d %.4f %.4f\n", e.m_at.m_x, e.m_at.m_y, e.m_yaw, e.m_kind, e.m_halfX, e.m_halfY);
                    for (auto& p : l.m_pickups) std::printf("pickup %.4f %.4f %d %d\n", p.m_at.m_x, p.m_at.m_y, p.m_kind, p.m_index);
                    for (auto& c : l.m_clutter) std::printf("clutter %.4f %.4f %.4f %d\n", c.m_at.m_x, c.m_at.m_y, c.m_yaw, c.m_kind);
                }
    }
}
