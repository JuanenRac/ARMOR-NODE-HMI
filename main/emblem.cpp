// A.R.M.O.R. - the emblem of the family (see emblem.hpp).
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include "emblem.hpp"

#include <initializer_list>

namespace armor::brand {
namespace {

// What one emblem is: kept in the object's user data as one number, so nothing is allocated. Bit 0: the sun; the scale in the bits above.
constexpr std::intptr_t kSunBit = 1;

struct Point {
  int x, y;
};
constexpr Point kShield[] = {{0, -48}, {38, -30}, {38, 10}, {33, 24}, {22, 36}, {0, 48}, {-22, 36}, {-33, 24}, {-38, 10}, {-38, -30}, {0, -48}};
constexpr Point kHexagon[] = {{0, -58}, {50, -29}, {50, 29}, {0, 58}, {-50, 29}, {-50, -29}, {0, -58}};

struct Canvas {
  lv_layer_t* layer;
  int cx, cy, scale;
  int at(int units) const { return units * scale / 256; }

  void arc(int radius, int start, int end, int width, std::uint32_t colour, lv_opa_t opa) const {
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.center.x = cx;
    dsc.center.y = cy;
    dsc.radius = static_cast<std::uint16_t>(radius);
    dsc.start_angle = static_cast<lv_value_precise_t>(start);
    dsc.end_angle = static_cast<lv_value_precise_t>(end);
    dsc.width = width < 1 ? 1 : width;
    dsc.color = lv_color_hex(colour);
    dsc.opa = opa;
    lv_draw_arc(layer, &dsc);
  }
  void dashes(int radius, int turn, int step, int length, int width, std::uint32_t colour, lv_opa_t opa) const {
    for (int angle = 0; angle < 360; angle += step) {
      const int from = (angle + turn) % 360;
      arc(radius, from, from + length, width, colour, opa);
    }
  }
  // a line between two points of the screen, with a wider faint one under it when `glow`
  void line(int x0, int y0, int x1, int y1, int width, std::uint32_t colour, lv_opa_t opa, bool glow, int dash = 0) const {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.p1.x = static_cast<lv_value_precise_t>(x0);
    dsc.p1.y = static_cast<lv_value_precise_t>(y0);
    dsc.p2.x = static_cast<lv_value_precise_t>(x1);
    dsc.p2.y = static_cast<lv_value_precise_t>(y1);
    dsc.color = lv_color_hex(colour);
    dsc.round_start = 1;
    dsc.round_end = 1;
    if (glow) {
      dsc.width = width + 5;
      dsc.opa = LV_OPA_20;
      lv_draw_line(layer, &dsc);
    }
    dsc.width = width < 1 ? 1 : width;
    dsc.opa = opa;
    if (dash <= 0) {
      lv_draw_line(layer, &dsc);
      return;
    }
    // dashes by hand: the software renderer only dashes level and upright lines
    for (int piece = 0; piece < dash; piece += 2) {
      dsc.p1.x = static_cast<lv_value_precise_t>(x0 + (x1 - x0) * piece / dash);
      dsc.p1.y = static_cast<lv_value_precise_t>(y0 + (y1 - y0) * piece / dash);
      dsc.p2.x = static_cast<lv_value_precise_t>(x0 + (x1 - x0) * (piece + 1) / dash);
      dsc.p2.y = static_cast<lv_value_precise_t>(y0 + (y1 - y0) * (piece + 1) / dash);
      lv_draw_line(layer, &dsc);
    }
  }
  void outline(const Point* points, int count, int width, std::uint32_t colour, lv_opa_t opa, bool glow, int dash) const {
    for (int i = 0; i + 1 < count; ++i)
      line(cx + at(points[i].x), cy + at(points[i].y), cx + at(points[i + 1].x), cy + at(points[i + 1].y), width, colour, opa, glow, dash);
  }
};

// The angle of the animation, in degrees, kept as the object's "value": 0 while nothing moves.
int g_turn = 0;

void draw(lv_event_t* event) {
  lv_obj_t* object = static_cast<lv_obj_t*>(lv_event_get_target(event));
  const auto data = reinterpret_cast<std::intptr_t>(lv_event_get_user_data(event));
  lv_area_t area;
  lv_obj_get_coords(object, &area);
  const Canvas canvas{lv_event_get_layer(event), (area.x1 + area.x2 + 1) / 2, (area.y1 + area.y2 + 1) / 2, static_cast<int>(data >> 1)};
  const int turn = g_turn;
  const int thin = canvas.at(1);
  canvas.dashes(canvas.at(92), turn, 15, 9, thin + 1, kGreen, LV_OPA_40);
  canvas.dashes(canvas.at(82), 360 - turn, 10, 4, thin, kCyan, LV_OPA_40);
  canvas.arc(canvas.at(70), 0, 360, canvas.at(70), kMetal, LV_OPA_COVER);   // a disc: an arc as wide as its radius
  canvas.arc(canvas.at(70) + 3, 0, 360, thin + 6, kGreen, LV_OPA_10);
  canvas.arc(canvas.at(70), 0, 360, thin + 1, kGreen, LV_OPA_COVER);
  canvas.outline(kHexagon, 7, thin, kCyan, LV_OPA_50, false, 7);
  canvas.arc(canvas.at(34), 0, 360, canvas.at(34), kInk, LV_OPA_COVER);
  canvas.outline(kShield, 11, thin + 2, kGreen, LV_OPA_COVER, true, 0);
  // the radar sweep: six slices, brighter towards its leading edge
  const int lead = (turn * 3 + 322) % 360;
  for (int slice = 0; slice < 6; ++slice) {
    const int from = (lead + 360 - 52 + slice * 9) % 360;
    canvas.arc(canvas.at(30), from, from + 9, canvas.at(30), kGreen, static_cast<lv_opa_t>(12 + slice * 16));
  }
  canvas.line(canvas.cx, canvas.cy, canvas.cx + lv_trigo_cos(static_cast<std::int16_t>(lead)) * canvas.at(30) / 32767,
              canvas.cy + lv_trigo_sin(static_cast<std::int16_t>(lead)) * canvas.at(30) / 32767, thin + 1, kGreen, LV_OPA_COVER, false);
  const int in = canvas.at(26), out = canvas.at(50);
  canvas.line(canvas.cx - out, canvas.cy, canvas.cx - in, canvas.cy, thin + 1, kGreen, LV_OPA_COVER, false);
  canvas.line(canvas.cx + in, canvas.cy, canvas.cx + out, canvas.cy, thin + 1, kGreen, LV_OPA_COVER, false);
  canvas.line(canvas.cx, canvas.cy - out, canvas.cx, canvas.cy - in, thin + 1, kGreen, LV_OPA_COVER, false);
  canvas.line(canvas.cx, canvas.cy + in, canvas.cx, canvas.cy + out, thin + 1, kGreen, LV_OPA_COVER, false);
  if ((data & kSunBit) != 0) {
    canvas.arc(canvas.at(8), 0, 360, canvas.at(8), kSun, LV_OPA_COVER);
    for (int ray = 0; ray < 360; ray += 45) {
      const int c = lv_trigo_cos(static_cast<std::int16_t>(ray)), s = lv_trigo_sin(static_cast<std::int16_t>(ray));
      canvas.line(canvas.cx + c * canvas.at(12) / 32767, canvas.cy + s * canvas.at(12) / 32767, canvas.cx + c * canvas.at(17) / 32767, canvas.cy + s * canvas.at(17) / 32767, thin + 2, kSun,
                  LV_OPA_COVER, false);
    }
  } else {
    canvas.arc(canvas.at(4), 0, 360, canvas.at(4), 0xFFFFFF, LV_OPA_COVER);
  }
}

void turn_to(void* object, std::int32_t value) {
  g_turn = static_cast<int>(value);
  lv_obj_invalidate(static_cast<lv_obj_t*>(object));
}

void gone(lv_event_t*) { g_turn = 0; }

void draw_backdrop(lv_event_t* event) {
  lv_obj_t* object = static_cast<lv_obj_t*>(lv_event_get_target(event));
  lv_area_t a;
  lv_obj_get_coords(object, &a);
  const Canvas canvas{lv_event_get_layer(event), 0, 0, 256};
  const int left = a.x1, top = a.y1, right = a.x2, bottom = a.y2;
  const auto corner = [&](int x, int y, int dx, int dy, std::uint32_t colour) {
    canvas.line(x, y, x + 30 * dx, y, 4, colour, LV_OPA_COVER, false);
    canvas.line(x, y, x, y + 30 * dy, 4, colour, LV_OPA_COVER, false);
  };
  corner(left + 12, top + 12, 1, 1, kGreen);
  corner(right - 12, top + 12, -1, 1, kCyan);
  corner(left + 12, bottom - 12, 1, -1, kGreen);
  corner(right - 12, bottom - 12, -1, -1, kCyan);
  // three circuit traces from each side, ending in a node
  struct Trace {
    int y, reach, drop;
  };
  for (const Trace& t : {Trace{120, 250, 40}, Trace{250, 300, 0}, Trace{380, 250, -40}}) {
    for (int side = 0; side < 2; ++side) {
      const std::uint32_t colour = side == 0 ? kGreen : kCyan;
      const auto x = [&](int from_edge) { return side == 0 ? left + from_edge : right - from_edge; };
      canvas.line(x(13), top + t.y, x(t.reach - 80), top + t.y, 2, colour, LV_OPA_20, false);
      canvas.line(x(t.reach - 80), top + t.y, x(t.reach - 40), top + t.y + t.drop, 2, colour, LV_OPA_20, false);
      canvas.line(x(t.reach - 40), top + t.y + t.drop, x(t.reach), top + t.y + t.drop, 2, colour, LV_OPA_20, false);
      canvas.line(x(t.reach), top + t.y + t.drop, x(t.reach), top + t.y + t.drop, 9, colour, LV_OPA_COVER, false);
    }
  }
}

lv_obj_t* bare(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* object = lv_obj_create(parent);
  lv_obj_remove_style_all(object);
  lv_obj_set_pos(object, x, y);
  lv_obj_set_size(object, w, h);
  lv_obj_remove_flag(object, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
  return object;
}

}  // namespace

lv_obj_t* emblem(lv_obj_t* parent, int centre_x, int centre_y, int scale, bool moving, bool sun_core) {
  const int radius = 96 * scale / 256;
  lv_obj_t* object = bare(parent, centre_x - radius, centre_y - radius, radius * 2, radius * 2);
  const std::intptr_t data = (static_cast<std::intptr_t>(scale) << 1) | (sun_core ? kSunBit : 0);
  lv_obj_add_event_cb(object, draw, LV_EVENT_DRAW_MAIN, reinterpret_cast<void*>(data));
  lv_obj_add_event_cb(object, gone, LV_EVENT_DELETE, nullptr);
  if (moving) {
    lv_anim_t turning;
    lv_anim_init(&turning);
    lv_anim_set_var(&turning, object);
    lv_anim_set_exec_cb(&turning, turn_to);
    lv_anim_set_values(&turning, 0, 359);
    lv_anim_set_duration(&turning, 12000);
    lv_anim_set_repeat_count(&turning, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&turning);
  }
  return object;
}

void backdrop(lv_obj_t* parent, int width, int height) {
  lv_obj_t* object = bare(parent, 0, 0, width, height);
  lv_obj_add_event_cb(object, draw_backdrop, LV_EVENT_DRAW_MAIN, nullptr);
}

}  // namespace armor::brand
