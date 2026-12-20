// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdlib>
#include <iostream>

#define CHECK(...)                                                                                                     \
	do {                                                                                                           \
		if (!(__VA_ARGS__)) {                                                                                  \
			std::cerr << __FILE__ << ':' << __LINE__ << " failed: " #__VA_ARGS__ << '\n';                     \
			std::exit(1);                                                                                  \
		}                                                                                                      \
	} while (false)
