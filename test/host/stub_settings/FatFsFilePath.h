// SPDX-License-Identifier: MIT
// Copyright (c) 2026 pico-zxspectrum contributors
// (for test_settings.cpp)
#pragma once
#include <string>
class FatFsFilePath {
  std::string _s;
public:
  FatFsFilePath(const char* f) : _s(f) {}
  void push(const char* f) { _s += "/"; _s += f; }
  void appendTo(std::string& s) { s += _s; }
};
