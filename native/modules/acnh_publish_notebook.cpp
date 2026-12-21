// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

#include "acnh_publish.h"
#include "acnh_publish_detail.h"

#include "acnh_close_mark.h"
#include "acnh_lang.h"

namespace acnh {

using namespace pub;

namespace {

constexpr size_t Langs = static_cast<size_t>(Lang::Count);
struct Words {
    const char* name;
    std::array<const char*, Langs> by;
};
// WHY: the keyboard languages in Lang order: USen, USes, USfr, EUen, EUde, EUes, EUfr, EUit, EUnl, EUru, JPja, KRko, CNzh, TWzh
enum { WName, WNew, WDel, WDone, WFull };
constexpr Words OwnWords[] = {
    {"txt.note.name",
     {"Notebook", "Cuaderno", "Carnet", "Notebook", "Notizbuch", "Cuaderno", "Carnet", "Taccuino", "Notitieboek", "Блокнот", "メモ帳", "메모장",
      "记事本", "記事本"}},
    {"txt.note.new",
     {"New note", "Nueva nota", "Nouvelle note", "New note", "Neue Notiz", "Nueva nota", "Nouvelle note", "Nuova nota", "Nieuwe notitie",
      "Заметка", "新しいメモ", "새 메모", "新建笔记", "新增筆記"}},
    {"txt.note.del",
     {"Delete", "Borrar", "Supprimer", "Delete", "Löschen", "Borrar", "Supprimer", "Elimina", "Wissen", "Удалить", "消す", "삭제", "删除", "刪除"}},
    {"txt.note.done",
     {"Done", "Listo", "Terminé", "Done", "Fertig", "Listo", "Terminé", "Fatto", "Klaar", "Готово", "完了", "완료", "完成", "完成"}},
    {"txt.note.full",
     {"Full", "Lleno", "Plein", "Full", "Voll", "Lleno", "Plein", "Pieno", "Vol", "Заполнено", "いっぱい", "가득 참", "已满", "已滿"}},
};
struct Sign {
    const char *name, *text;
};
constexpr Sign Signs[] = {{"txt.note.comma", ","}, {"txt.note.dot", "."}, {"txt.note.dak", "゛"}, {"txt.note.han", "゜"}, {"txt.note.small", "小"}};

size_t LangIndex(int lang) {
    return lang >= 0 && lang < static_cast<int>(Langs) ? static_cast<size_t>(lang) : 0;
}

}

void Publisher::NoteStatus(Out& o) {
    o.I("ui.note", page != 5 ? 0 : note_open ? 16 : close_mark::Leaving(note_closed, live::NowMs(), note_close_ms) ? 17 : 0);
    for (const Words& w : OwnWords)
        o.T(w.name, w.by[LangIndex(lang)]);
    for (const int k : {WName, WNew})
        o.I(std::string{OwnWords[k].name} + ".w", widths.Measure(OwnWords[k].by[LangIndex(lang)]));
    for (const Sign& s : Signs)
        o.T(s.name, s.text);
}

bool Publisher::NoteAction(std::string_view n, int64_t v) {
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    if (n == "note_none")
        return true;
    if (n == "note_open") {
        if (page != 5)
            return false;
        note_open = true, note_closed = false;
        cal_view.closed = false;
        ++ui_nav;
        ui_back = ui_nav;
        note_page.Open(note, ms);
        return true;
    }
    if (!note_open)
        return n == "note_close";
    if (n == "note_close") {
        note_open = false, note_closed = true;
        note_close_ms = live::NowMs();
        ++ui_nav;
        ui_back = ui_nav;
        note_page.Close(note);
        return true;
    }
    return note_page.Do(note, n, v, ms);
}

void Publisher::BuildNotebook(const EdenDsmodHostApi& host) {
    const int64_t ms = static_cast<int64_t>(live::NowMs());
    if (!note_attached) {
        note_attached = true;
        note_page.Use([this](const std::string& t) { return static_cast<int>(widths.Measure(t)); }, [this](char32_t c) { return widths.Has(c); });
        note_page.Attach(note);
    }
    const size_t l = LangIndex(lang);
    if (note_lang != static_cast<int>(l)) {
        note_lang = static_cast<int>(l);
        note_page.SetLang(note_lang);
        note_page.SetWords(OwnWords[WNew].by[l], OwnWords[WFull].by[l]);
    }
    if (note_open && note.Ready() && note.Count() > 0 && note.Open() < 0)
        note_page.Open(note, ms);
    if (note_page.Facts(note, ms)) {
        o_note.ints = note_page.ints;
        o_note.texts = note_page.texts;
    }
    Emit(host, o_note); // WHY: the runtime forgets all values between two ticks
}

}
