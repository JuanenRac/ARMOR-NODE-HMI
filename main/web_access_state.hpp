// ARMOR-NODE-HMI - what the web access is doing now, for the Web page of the screen. (web_server.hpp is the copy of the shared base, so this lives beside it.)
// Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
#pragma once
#include "core/web_access.hpp"

namespace armor::web {

struct Access {
  webaccess::State state = webaccess::State::kOff;
  bool http = false, https = false;
};
Access access();

}  // namespace armor::web
