// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "acnh_lang.h"

namespace acnh::ending {

enum Article { None, Indefinite, Definite };

inline int Form(Lang lang, Article article, int case_index) {
    return lang == Lang::EUnl && article == Definite ? 3 : case_index;
}

}
