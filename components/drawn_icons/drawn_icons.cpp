#include "drawn_icons.h"

#include <array>
#include <cmath>
#include <mutex>
#include <vector>

namespace drawn_icons {
namespace {

// Primitives in the design's 24-unit SVG grid.
struct Segment {
    float x1, y1, x2, y2;
};
struct Circle {
    float cx, cy, r;
    bool filled;
};
struct Point {
    float x, y;
};
struct Shape {
    std::vector<Segment> segments;
    std::vector<Circle> circles;
    std::vector<std::vector<Point>> polygons;  // filled
};

constexpr float kPi = 3.14159265f;
constexpr float kStrokeHalf = 1.1f;  // stroke 2.2, round caps
constexpr int kStride = (kSize + 7) / 8;
constexpr int kSupersample = 4;

void AddPolyline(Shape* shape, std::initializer_list<std::array<float, 2>> points, bool closed)
{
    const std::array<float, 2>* prev = nullptr;
    const std::array<float, 2>* first = nullptr;
    for (const auto& point : points) {
        if (prev != nullptr) {
            shape->segments.push_back({(*prev)[0], (*prev)[1], point[0], point[1]});
        } else {
            first = &point;
        }
        prev = &point;
    }
    if (closed && prev != nullptr && first != nullptr && prev != first) {
        shape->segments.push_back({(*prev)[0], (*prev)[1], (*first)[0], (*first)[1]});
    }
}

// Arc from start_deg to end_deg (0 = +x, 90 = +y, i.e. screen-down), as short segments.
void AddArc(Shape* shape, float cx, float cy, float r, float start_deg, float end_deg)
{
    const int steps = 24;
    float prev_x = cx + r * std::cos(start_deg * kPi / 180.0f);
    float prev_y = cy + r * std::sin(start_deg * kPi / 180.0f);
    for (int i = 1; i <= steps; ++i) {
        const float a = (start_deg + (end_deg - start_deg) * i / steps) * kPi / 180.0f;
        const float x = cx + r * std::cos(a);
        const float y = cy + r * std::sin(a);
        shape->segments.push_back({prev_x, prev_y, x, y});
        prev_x = x;
        prev_y = y;
    }
}

void AddBell(Shape* shape)
{
    AddPolyline(shape, {{6, 11}, {6, 16.5f}, {4.5f, 18}, {19.5f, 18}, {18, 16.5f}, {18, 11}},
                false);
    AddArc(shape, 12, 11, 6, 180, 360);       // dome over the top
    AddArc(shape, 12, 20.5f, 2, 0, 180);      // clapper
}

void AddSpeaker(Shape* shape)
{
    AddPolyline(shape, {{4, 9.5f}, {8, 9.5f}, {12.5f, 5.5f}, {12.5f, 18.5f}, {8, 14.5f}, {4, 14.5f}},
                true);
}

// Filled four-point star (the design's sparkle), concave sides.
void AddStar4(Shape* shape, float cx, float cy, float r)
{
    const float k = r * 0.28f;
    shape->polygons.push_back({{cx, cy - r}, {cx + k, cy - k}, {cx + r, cy}, {cx + k, cy + k},
                               {cx, cy + r}, {cx - k, cy + k}, {cx - r, cy}, {cx - k, cy - k}});
}

Shape BuildShape(DrawnIconId id)
{
    Shape s;
    switch (id) {
        case DrawnIconId::kInfo:
            s.circles.push_back({12, 12, 9.5f, false});
            s.segments.push_back({12, 11, 12, 16.5f});
            s.circles.push_back({12, 7.8f, 1.4f, true});
            break;
        case DrawnIconId::kTag:
            AddPolyline(&s,
                        {{3.5f, 12.2f}, {3.5f, 4.5f}, {4.5f, 3.5f}, {12.2f, 3.5f}, {20.5f, 11.8f},
                         {20.5f, 12.6f}, {13.2f, 19.9f}, {12.4f, 19.9f}},
                        true);
            s.circles.push_back({8, 8, 1.3f, false});
            break;
        case DrawnIconId::kBell:
            AddBell(&s);
            break;
        case DrawnIconId::kBellOff:
            AddBell(&s);
            s.segments.push_back({3, 3, 21, 21});
            break;
        case DrawnIconId::kLoud:
            AddSpeaker(&s);
            AddArc(&s, 12.5f, 12, 4, -45, 45);
            AddArc(&s, 12.5f, 12, 7.5f, -50, 50);
            break;
        case DrawnIconId::kQuiet:
            AddSpeaker(&s);
            s.segments.push_back({16, 9.5f, 21, 14.5f});
            s.segments.push_back({21, 9.5f, 16, 14.5f});
            break;
        case DrawnIconId::kArchive:
            AddPolyline(&s, {{3, 4}, {21, 4}, {21, 9}, {3, 9}}, true);
            AddPolyline(&s, {{5, 9}, {5, 19}, {6, 20}, {18, 20}, {19, 19}, {19, 9}}, false);
            s.segments.push_back({10, 13, 14, 13});
            break;
        case DrawnIconId::kRestore:
            AddArc(&s, 12, 12, 8, 200, 500);
            AddPolyline(&s, {{3, 5.5f}, {4.5f, 9.5f}, {8.5f, 8.5f}}, false);
            break;
        case DrawnIconId::kBook:
            AddPolyline(&s, {{12, 6}, {11, 5}, {4, 5}, {4, 19}, {11, 19}, {12, 20}}, false);
            AddPolyline(&s, {{12, 6}, {13, 5}, {20, 5}, {20, 19}, {13, 19}, {12, 20}}, false);
            s.segments.push_back({12, 6, 12, 20});
            break;
        case DrawnIconId::kLed:
            s.circles.push_back({12, 10, 5, false});
            s.segments.push_back({10, 15, 10, 20});
            s.segments.push_back({14, 15, 14, 20});
            s.segments.push_back({12, 1.5f, 12, 2.5f});
            s.segments.push_back({4.5f, 3.5f, 5.5f, 4.5f});
            s.segments.push_back({19.5f, 3.5f, 18.5f, 4.5f});
            break;
        case DrawnIconId::kSparkles:
            AddStar4(&s, 9.5f, 13.5f, 7.5f);
            AddStar4(&s, 18.5f, 5.5f, 3.2f);
            AddStar4(&s, 19, 18.5f, 2.6f);
            break;
        case DrawnIconId::kChevronDown:
            AddPolyline(&s, {{6, 9}, {12, 15}, {18, 9}}, false);
            break;
        case DrawnIconId::kCount:
        default:
            break;
    }
    return s;
}

float SegmentDistance(const Segment& seg, float px, float py)
{
    const float dx = seg.x2 - seg.x1;
    const float dy = seg.y2 - seg.y1;
    const float len2 = dx * dx + dy * dy;
    float t = len2 > 0 ? ((px - seg.x1) * dx + (py - seg.y1) * dy) / len2 : 0;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    const float ex = seg.x1 + t * dx - px;
    const float ey = seg.y1 + t * dy - py;
    return std::sqrt(ex * ex + ey * ey);
}

bool InsidePolygon(const std::vector<Point>& poly, float x, float y)
{
    bool inside = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        if (((poly[i].y > y) != (poly[j].y > y)) &&
            (x < (poly[j].x - poly[i].x) * (y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)) {
            inside = !inside;
        }
    }
    return inside;
}

bool Inked(const Shape& shape, float x, float y)
{
    for (const auto& poly : shape.polygons) {
        if (InsidePolygon(poly, x, y)) {
            return true;
        }
    }
    for (const Segment& seg : shape.segments) {
        if (SegmentDistance(seg, x, y) <= kStrokeHalf) {
            return true;
        }
    }
    for (const Circle& circle : shape.circles) {
        const float d = std::hypot(x - circle.cx, y - circle.cy);
        if (circle.filled ? d <= circle.r : std::fabs(d - circle.r) <= kStrokeHalf) {
            return true;
        }
    }
    return false;
}

void Rasterize(const Shape& shape, uint8_t* out)
{
    const float scale = 24.0f / kSize;
    for (int row = 0; row < kSize; ++row) {
        for (int col = 0; col < kSize; ++col) {
            int hits = 0;
            for (int sy = 0; sy < kSupersample; ++sy) {
                for (int sx = 0; sx < kSupersample; ++sx) {
                    const float x = (col + (sx + 0.5f) / kSupersample) * scale;
                    const float y = (row + (sy + 0.5f) / kSupersample) * scale;
                    hits += Inked(shape, x, y) ? 1 : 0;
                }
            }
            if (hits * 2 >= kSupersample * kSupersample) {
                out[row * kStride + col / 8] |= static_cast<uint8_t>(0x80U >> (col & 7));
            }
        }
    }
}

constexpr size_t kIconCount = static_cast<size_t>(DrawnIconId::kCount);
std::array<std::array<uint8_t, kStride * kSize>, kIconCount> s_bitmaps = {};
std::array<EmbeddedImageAsset, kIconCount> s_assets = {};
std::once_flag s_once;

void BuildAll()
{
    for (size_t i = 0; i < kIconCount; ++i) {
        Rasterize(BuildShape(static_cast<DrawnIconId>(i)), s_bitmaps[i].data());
        s_assets[i] = {s_bitmaps[i].data(), static_cast<uint16_t>(kSize),
                       static_cast<uint16_t>(kSize), static_cast<uint16_t>(kStride),
                       ImageFormat::kMono1};
    }
}

}  // namespace

const EmbeddedImageAsset* Get(DrawnIconId id)
{
    const size_t index = static_cast<size_t>(id);
    if (index >= kIconCount) {
        return nullptr;
    }
    std::call_once(s_once, BuildAll);
    return &s_assets[index];
}

}  // namespace drawn_icons
