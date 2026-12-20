// ARMOR-NODE-HMI host tests - how much of the internal memory the data of the panel takes. On the board an allocation of up to CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL bytes goes to the
// internal RAM (the one the radio, TLS and the web servers need) and a bigger one to the external RAM. This test counts, with the value of sdkconfig.defaults, the bytes that stay
// allocated at or below that size while the panel holds a full answer of the server three times (the link, the copy handed out, the one before it) and its settings twice. The numbers
// are those of a computer, not a measurement on the board.
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>

#include "../core/hmi_config.hpp"
#include "../core/server_view.hpp"
#include "check.hpp"

namespace {
std::size_t g_internal_live = 0;
struct alignas(std::max_align_t) Header {
  std::size_t size;
};
}  // namespace

void* operator new(std::size_t size) {
  auto* header = static_cast<Header*>(std::malloc(sizeof(Header) + size));
  if (header == nullptr) std::abort();
  header->size = size;
  if (size <= HMI_ALWAYSINTERNAL) g_internal_live += size;
  return header + 1;
}
void operator delete(void* memory) noexcept {
  if (memory == nullptr) return;
  Header* header = static_cast<Header*>(memory) - 1;
  if (header->size <= HMI_ALWAYSINTERNAL) g_internal_live -= header->size;
  std::free(header);
}
void operator delete(void* memory, std::size_t) noexcept { operator delete(memory); }

using namespace armor;

int main() {
  // six alarms, the most the summary carries, with long identifiers
  std::string alarms;
  for (int n = 0; n < 6; ++n)
    alarms += std::string(n == 0 ? "" : ",") + R"({"id":"alarm-0123456789abcdef0123456789abcdef","code":"intrusion_in_a_zone","severity":"critical","source_type":"node",)" +
              R"("source_id":"radar-node-of-the-garden-0001","raised_at":"2026-01-01T09:30:00.000Z","acknowledged":false})";
  const std::string answer = R"({"mode":"armed","revision":7,"nodes":{"online":12,"total":12},"alarms":{"active":6,"unacknowledged":6,"items":[)" + alarms + "]}}";
  // the setting that is largest: the certificate of a broker's authority, 2 KB
  config::Settings settings;
  settings.mqtt.ca_pem.assign(2048, 'A');

  const std::size_t before = g_internal_live;
  {
    hmi::Summary link;
    CHECK(hmi::parse_summary(answer, link));
    CHECK(link.alarms.size() == 6);
    const hmi::Summary view = link;
    const hmi::Summary previous = view;
    const config::Settings held = settings;
    const config::Settings copy = held;
    CHECK(previous.alarms.size() == 6 && copy.mqtt.ca_pem.size() == 2048);
    const std::size_t bytes = g_internal_live - before;
    std::printf("internal bytes held by the data of the panel (allocations up to %d bytes): %zu\n", static_cast<int>(HMI_ALWAYSINTERNAL), bytes);
    CHECK(bytes <= 16 * 1024);   // the budget of the panel's data in the internal RAM
  }
  CHECK(g_internal_live == before);   // and nothing is left behind

  FINISH("test_memory_budget");
}
