// SAVE EDITOR page (included into launcher_public.cpp's anonymous namespace).
//
// Edits the game's save data file ups.dat (format: docs/SAVE_FORMAT.md):
// money, play time, inventories and collections. Everything is edited in
// memory; nothing touches the file until SAVE. It opens the save the recomp
// uses (userdata/<profile>/544307D2/00000001/ups.dat/ups.dat, the most
// recently written profile) and CHOOSE FILE... opens any other ups.dat.
// BACKUP SAVE... copies userdata to a folder the player picks.
// Every byte the editor does not change is written back unchanged.

#include "launcher_save_names.inc"

constexpr size_t kSaveSize = 51200;
constexpr size_t kPlayTimeOffset = 0x70;
constexpr size_t kMoneyOffset = 26396;
constexpr size_t kInventoryOffset = 26436;
constexpr size_t kInventoryStride = 408;
constexpr int kSlotCount = 51;
constexpr size_t kCollectionOffset = 34000;
constexpr uint32_t kMoneyMax = 9999999;  // typed amounts; players report that 99,999,999 crashes the game
constexpr int kGirlCount = 9;
const wchar_t* const kGirlNames[kGirlCount] = {L"Tina", L"Kasumi", L"Helena", L"Lei Fang", L"Ayane",
                                               L"Hitomi", L"Lisa", L"Christie", L"Kokoro"};
const wchar_t* const kGiverNames[10] = {L"Tina", L"Kasumi", L"Helena", L"Lei Fang", L"Ayane",
                                        L"Hitomi", L"Lisa", L"Christie", L"Kokoro", L"Zack"};
constexpr uint16_t kWrappingFirst = 706, kWrappingLast = 755;

enum class SaveTab { kGirls, kCollections, kGeneral };

struct SaveEditorState {
  std::filesystem::path file;  // the ups.dat being edited
  bool recomp_save = false;    // the save the recomp uses (not a chosen file)
  std::vector<uint8_t> original, data;
  std::wstring error;          // why no save is open
  SaveTab tab = SaveTab::kGirls;
  int girl = 0;
  int slot = -1;               // selected inventory slot
  int inventory_tab = 0;       // swimsuits / accessories / items
  int category = 0;            // collections: swimsuits / accessories / items
  int page = 0;
  bool picker = false;         // item picker open (for the selected slot)
  int picker_category = 0;
  int picker_page = 0;
  bool guide = false;          // INFORMATION guide open
  float guide_scroll = 0;      // design pixels scrolled
  std::wstring note;
  bool note_error = false;
};
SaveEditorState g_save;

// Number box being typed into (money, play time, amount).
struct NumberEdit {
  int key = -1;
  std::wstring text;
  uint32_t max = 0;
  std::function<void(uint32_t)> commit;
  bool fresh = true;  // the first digit typed replaces the shown value
};
NumberEdit g_number;
int g_number_hit = -1;  // hit area of the box being typed into (clicking it keeps typing)

bool SaveDirty() { return !g_save.data.empty() && g_save.data != g_save.original; }

uint8_t SaveU8(size_t at) { return g_save.data[at]; }
uint16_t SaveU16(size_t at) { return uint16_t(g_save.data[at] << 8 | g_save.data[at + 1]); }
uint32_t SaveU32(size_t at) {
  return uint32_t(g_save.data[at]) << 24 | uint32_t(g_save.data[at + 1]) << 16 |
         uint32_t(g_save.data[at + 2]) << 8 | uint32_t(g_save.data[at + 3]);
}
void SetSaveU8(size_t at, uint8_t v) { g_save.data[at] = v; }
void SetSaveU16(size_t at, uint16_t v) {
  g_save.data[at] = uint8_t(v >> 8);
  g_save.data[at + 1] = uint8_t(v);
}
void SetSaveU32(size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) g_save.data[at + size_t(i)] = uint8_t(v >> (24 - 8 * i));
}

void SaveNote(std::wstring text, bool error = false) {
  g_save.note = std::move(text);
  g_save.note_error = error;
}

// The profile name stored at 0x08 (UTF-16BE, up to 16 characters).
std::wstring SaveProfileName() {
  std::wstring name;
  for (size_t at = 8; at + 1 < 0x70 && name.size() < 16; at += 2) {
    const wchar_t c = wchar_t(SaveU16(at));
    if (!c) break;
    name += c;
  }
  return name;
}

// The save the recomp uses: the profile folder whose ups.dat was written last.
std::filesystem::path RecompSaveFile() {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::path best;
  fs::file_time_type best_time{};
  for (auto it = fs::directory_iterator(g_root / L"userdata", ec); !ec && it != fs::directory_iterator();
       it.increment(ec)) {
    const fs::path file = it->path() / L"544307D2" / L"00000001" / L"ups.dat" / L"ups.dat";
    std::error_code file_ec;
    if (!fs::is_regular_file(file, file_ec)) continue;
    const auto time = fs::last_write_time(file, file_ec);
    if (file_ec) continue;
    if (best.empty() || time > best_time) {
      best = file;
      best_time = time;
    }
  }
  return best;
}

bool LoadSaveFile(const std::filesystem::path& file, bool recomp_save) {
  std::ifstream in(file, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (!in.good() && !in.eof()) {
    SaveNote(L"Could not read " + file.filename().wstring() + L".", true);
    return false;
  }
  if (bytes.size() != kSaveSize) {
    SaveNote(L"That file is not a DOAX2 ups.dat (" + std::to_wstring(bytes.size()) +
                 L" bytes, expected 51,200). Open the ups.dat extracted from the CON, not the CON itself.",
             true);
    return false;
  }
  g_save.file = file;
  g_save.recomp_save = recomp_save;
  g_save.original = bytes;
  g_save.data = std::move(bytes);
  g_save.error.clear();
  g_save.slot = -1;
  g_save.picker = false;
  SaveNote(L"");
  return true;
}

void OpenSaveEditor() {
  g_number.key = -1;
  g_save.guide = false;
  g_page = Page::kSaveEditor;
  if (!g_save.data.empty()) return;  // keep the open file and its unsaved changes
  const auto file = RecompSaveFile();
  if (file.empty()) {
    g_save.error = L"No save found yet. Play the game and save once, or press CHOOSE FILE... to open a ups.dat.";
    return;
  }
  if (!LoadSaveFile(file, true)) g_save.error = g_save.note;
}

// Asks before throwing away unsaved changes. True when it is fine to go on.
bool WriteSaveFile();
bool ConfirmDiscardSaveChanges(const wchar_t* action) {
  if (!SaveDirty()) return true;
  const std::wstring text = std::wstring(L"You have unsaved changes. Save them before ") + action + L"?";
  const int answer = MessageBoxW(g_window, text.c_str(), L"DOAX2 Recomp Save Editor",
                                 MB_YESNOCANCEL | MB_ICONQUESTION);
  if (answer == IDCANCEL) return false;
  if (answer == IDYES) return WriteSaveFile();
  return true;
}

void LeaveSaveEditor() {
  if (!ConfirmDiscardSaveChanges(L"leaving the editor")) return;
  g_save.original = g_save.data;  // discarded or saved: start clean next time
  g_save = SaveEditorState{};
  g_number.key = -1;
  g_page = Page::kMain;
}

// Writes the edited data over the file: to a temporary file next to it first,
// then replaces the file, so a failed write never leaves half a save.
bool WriteSaveFile() {
  if (g_save.data.size() != kSaveSize) return false;
  if (g_save.recomp_save && GameRunning()) {
    SaveNote(L"Close the game before saving: it may overwrite the save.", true);
    MessageBoxW(g_window, L"Close the game before saving changes to your save.", L"DOAX2 Recomp Save Editor",
                MB_OK | MB_ICONWARNING);
    return false;
  }
  const std::filesystem::path temp = g_save.file.wstring() + L".editing";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(g_save.data.data()), std::streamsize(g_save.data.size()));
    if (!out) {
      std::error_code ec;
      std::filesystem::remove(temp, ec);
      SaveNote(L"Could not write the save. Is the folder read-only?", true);
      return false;
    }
  }
  if (!MoveFileExW(temp.c_str(), g_save.file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    std::error_code ec;
    std::filesystem::remove(temp, ec);
    SaveNote(L"Could not replace the save (Windows error " + std::to_wstring(GetLastError()) + L").", true);
    return false;
  }
  g_save.original = g_save.data;
  SaveNote(L"Saved.");
  return true;
}

// Folder or file chooser (Windows' own dialog). Empty when cancelled.
std::filesystem::path ChooseWithDialog(bool folder, const wchar_t* title) {
  std::filesystem::path result;
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  IFileOpenDialog* dialog = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    dialog->SetTitle(title);
    if (!folder) {
      const COMDLG_FILTERSPEC filters[] = {{L"DOAX2 save data (ups.dat)", L"ups.dat"}, {L"All files", L"*.*"}};
      dialog->SetFileTypes(2, filters);
    }
    if (SUCCEEDED(dialog->Show(g_window))) {
      IShellItem* item = nullptr;
      if (SUCCEEDED(dialog->GetResult(&item))) {
        PWSTR path = nullptr;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
          result = path;
          CoTaskMemFree(path);
        }
        item->Release();
      }
    }
    dialog->Release();
  }
  if (SUCCEEDED(init)) CoUninitialize();
  return result;
}

// Copies userdata (saves, album photos, achievements; not the shader cache)
// into a new dated folder inside the chosen one, like the automatic backup.
void BackupSaveTo() {
  namespace fs = std::filesystem;
  const fs::path chosen = ChooseWithDialog(true, L"Choose where to put the save backup");
  if (chosen.empty()) return;
  const fs::path source = g_root / L"userdata";
  std::error_code ec;
  if (!fs::is_directory(source, ec)) {
    SaveNote(L"There is no userdata folder to back up yet.", true);
    return;
  }
  SYSTEMTIME now;
  GetLocalTime(&now);
  wchar_t name[96];
  swprintf(name, 96, L"DOAX2 Recomp save backup %04u-%02u-%02u %02u-%02u-%02u", now.wYear, now.wMonth, now.wDay,
           now.wHour, now.wMinute, now.wSecond);
  const fs::path target = chosen / name;
  bool ok = fs::create_directories(target, ec) && !ec;
  for (auto it = fs::recursive_directory_iterator(source, ec); ok && !ec && it != fs::recursive_directory_iterator();
       it.increment(ec)) {
    const fs::path relative = fs::relative(it->path(), source, ec);
    if (ec) { ok = false; break; }
    if (_wcsicmp(relative.begin()->c_str(), L"cache") == 0) {
      if (it->is_directory()) it.disable_recursion_pending();
      continue;
    }
    if (it->is_directory(ec)) {
      fs::create_directories(target / relative, ec);
    } else {
      fs::copy_file(it->path(), target / relative, fs::copy_options::overwrite_existing, ec);
    }
    if (ec) ok = false;
  }
  if (ok && !ec)
    SaveNote(L"Backed up to " + target.wstring());
  else
    SaveNote(L"The backup failed (" + Widen(ec.message()) + L"). Check that the folder is writable.", true);
}

void ChooseOtherSave() {
  if (!ConfirmDiscardSaveChanges(L"opening another file")) return;
  const auto file = ChooseWithDialog(false, L"Open a DOAX2 ups.dat");
  if (file.empty()) return;
  const auto recomp = RecompSaveFile();
  std::error_code ec;
  const bool is_recomp = !recomp.empty() && std::filesystem::equivalent(file, recomp, ec);
  LoadSaveFile(file, is_recomp);
}

// One line of text cut with "..." instead of wrapping (list entries).
void DrawSingleLine(Graphics& g, const std::wstring& text, const RectF& rect, float size, bool bold, const Color& color) {
  FontFamily family(L"Segoe UI");
  Font font(&family, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
  StringFormat format;
  format.SetAlignment(StringAlignmentNear);
  format.SetLineAlignment(StringAlignmentCenter);
  format.SetTrimming(StringTrimmingEllipsisCharacter);
  format.SetFormatFlags(StringFormatFlagsNoWrap);
  SolidBrush brush(color);
  g.DrawString(text.c_str(), -1, &font, rect, &format, &brush);
}

// ---- number boxes

void CommitNumberEdit() {
  if (g_number.key < 0) return;
  uint64_t value = 0;
  for (wchar_t c : g_number.text) value = std::min<uint64_t>(value * 10 + uint64_t(c - L'0'), 0xFFFFFFFFull);
  const auto commit = std::move(g_number.commit);
  const uint32_t max = g_number.max;
  g_number = NumberEdit{};
  if (commit) commit(uint32_t(std::min<uint64_t>(value, max)));
}

void DrawNumberBox(Graphics& g, const RectF& r, int key, uint32_t value, uint32_t max,
                   std::function<void(uint32_t)> commit) {
  const bool editing = g_number.key == key;
  const int id = AddHit(r, [key, value, max, commit] {
    g_number = NumberEdit{key, std::to_wstring(value), max, commit};
  });
  if (editing) g_number_hit = id;
  GraphicsPath path;
  RoundedRect(path, r, 14);
  SolidBrush fill(editing ? Color(250, 255, 255, 255) : Color(235, 8, 36, 84));
  g.FillPath(&fill, &path);
  Pen border(editing ? kLime : WithAlpha(kWhite, BYTE(id == g_hover ? 255 : 170)), editing ? 3.5f : 2.0f);
  g.DrawPath(&border, &path);
  std::wstring text = editing ? (g_number.fresh ? L"[" + g_number.text + L"]" : g_number.text + L"|")
                               : std::to_wstring(value);
  DrawText(g, text, RectF(r.X + 14, r.Y, r.Width - 28, r.Height), 24, true, editing ? kNavy : kWhite,
           StringAlignmentFar, StringAlignmentCenter, !editing);
}

// ---- inventory

size_t SlotOffset(int girl, int slot) { return kInventoryOffset + size_t(girl) * kInventoryStride + size_t(slot) * 8; }

// 0 swimsuit, 1 accessory, 2 item, -1 other (nude or not an item).
int ItemCategory(uint16_t id) {
  if (id >= 1 && id <= 311) return 0;
  if (id >= 312 && id <= 487) return 1;
  if (id >= 488 && id < kSaveItemCount) return 2;
  return -1;
}

std::wstring ItemName(uint16_t id) {
  if (id == 0xFFFF) return L"(empty)";
  if (id < kSaveItemCount) return kSaveItemNames[id];
  return L"Special entry (" + std::to_wstring(id) + L")";
}

std::wstring StateName(uint8_t state) {
  if (state == 0) return L"In inventory";
  if (state >= 2 && state <= 4) return L"Worn";
  if (state >= 10 && state <= 19) return L"Present";
  return L"Other (" + std::to_wstring(state) + L")";
}

void ClearSlot(int girl, int slot) {
  const size_t at = SlotOffset(girl, slot);
  const uint8_t empty[8] = {0xFF, 0xFF, 0, 0, 0, 0xFF, 0, 0};
  std::copy(std::begin(empty), std::end(empty), g_save.data.begin() + std::ptrdiff_t(at));
}

// The game shows 48 inventory slots (1-48). Slots 49-51 are reserved: 51 holds
// a special entry and anything put in 49-51 is invisible in game. Each item's
// order byte is its position, unique per girl: 0-47 or 1-48 in real saves.
constexpr int kInventorySlots = 48;

bool IsNormalItem(uint16_t id) { return id < kSaveItemCount; }

int OrderBase(int girl) {
  for (int s = 0; s < kInventorySlots; ++s) {
    const size_t o = SlotOffset(girl, s);
    if (IsNormalItem(SaveU16(o)) && SaveU8(o + 5) == 0) return 0;
  }
  return 1;
}

bool OrderValid(int base, uint8_t order) { return order >= base && order < base + kInventorySlots; }

// The lowest position no other item in slots 1-48 uses.
uint8_t FreeOrder(int girl, int except_slot) {
  const int base = OrderBase(girl);
  bool used[256] = {};
  for (int s = 0; s < kInventorySlots; ++s) {
    const size_t o = SlotOffset(girl, s);
    if (s != except_slot && IsNormalItem(SaveU16(o))) used[SaveU8(o + 5)] = true;
  }
  for (int order = base; order < base + kInventorySlots; ++order)
    if (!used[order]) return uint8_t(order);
  return uint8_t(base + kInventorySlots - 1);
}

int FirstFreeSlot(int girl) {
  for (int s = 0; s < kInventorySlots; ++s)
    if (SaveU16(SlotOffset(girl, s)) == 0xFFFF) return s;
  return -1;
}

// Items in slots 49-51, or items whose positions are out of range or shared.
bool InventoryNeedsRepair(int girl) {
  for (int s = kInventorySlots; s < kSlotCount; ++s)
    if (IsNormalItem(SaveU16(SlotOffset(girl, s)))) return true;
  const int base = OrderBase(girl);
  bool used[256] = {};
  for (int s = 0; s < kInventorySlots; ++s) {
    const size_t o = SlotOffset(girl, s);
    if (!IsNormalItem(SaveU16(o))) continue;
    const uint8_t order = SaveU8(o + 5);
    if (!OrderValid(base, order) || used[order]) return true;
    used[order] = true;
  }
  return false;
}

// Moves items out of slots 49-51 into free slots and gives every item its
// own position. Returns how many items did not fit.
int RepairInventory(int girl) {
  int left = 0;
  for (int s = kInventorySlots; s < kSlotCount; ++s) {
    const size_t from = SlotOffset(girl, s);
    if (!IsNormalItem(SaveU16(from))) continue;
    const int to = FirstFreeSlot(girl);
    if (to < 0) {
      ++left;
      continue;
    }
    std::copy_n(g_save.data.begin() + std::ptrdiff_t(from), 8, g_save.data.begin() + std::ptrdiff_t(SlotOffset(girl, to)));
    SetSaveU8(SlotOffset(girl, to) + 5, 0xFF);  // renumbered below
    ClearSlot(girl, s);
  }
  const int base = OrderBase(girl);
  bool used[256] = {};
  std::vector<int> renumber;
  for (int s = 0; s < kInventorySlots; ++s) {
    const size_t o = SlotOffset(girl, s);
    if (!IsNormalItem(SaveU16(o))) continue;
    const uint8_t order = SaveU8(o + 5);
    if (OrderValid(base, order) && !used[order]) used[order] = true;
    else renumber.push_back(s);
  }
  int next = base;
  for (int s : renumber) {
    while (next < base + kInventorySlots - 1 && used[next]) ++next;
    used[next] = true;
    SetSaveU8(SlotOffset(girl, s) + 5, uint8_t(next));
  }
  return left;
}

// Puts an item in a slot. A new item gets the first free position; an
// existing one keeps its position, amount and wrapping.
void SetSlotItem(int girl, int slot, uint16_t id) {
  const size_t at = SlotOffset(girl, slot);
  if (SaveU16(at) == 0xFFFF) {
    SetSaveU16(at + 2, 0);
    SetSaveU8(at + 4, 0);
    SetSaveU8(at + 5, FreeOrder(girl, slot));
    SetSaveU16(at + 6, 0);
  } else {
    const uint8_t state = SaveU8(at + 4);
    if (state >= 2 && state <= 4 && ItemCategory(id) != ItemCategory(SaveU16(at))) SetSaveU8(at + 4, 0);
  }
  SetSaveU16(at, id);
}

// Worn: one item per category is worn, so wearing this one takes the others off.
void SetSlotState(int girl, int slot, uint8_t state) {
  const size_t at = SlotOffset(girl, slot);
  if (state >= 2 && state <= 4) {
    for (int s = 0; s < kSlotCount; ++s)
      if (s != slot && SaveU8(SlotOffset(girl, s) + 4) == state) SetSaveU8(SlotOffset(girl, s) + 4, 0);
  }
  SetSaveU8(at + 4, state);
}

void PaintSlotDetails(Graphics& g, const RectF& area) {
  const int girl = g_save.girl, slot = g_save.slot;
  if (slot < 0) {
    DrawText(g, L"Click a slot to change its item.", area, 22, false, Color(255, 205, 228, 250),
             StringAlignmentCenter, StringAlignmentCenter, false);
    return;
  }
  const size_t at = SlotOffset(girl, slot);
  const uint16_t id = SaveU16(at);
  float y = area.Y;
  DrawText(g, L"SLOT " + std::to_wstring(slot + 1), RectF(area.X, y, area.Width, 34), 22, true,
           Color(255, 160, 210, 255), StringAlignmentNear);
  y += 36;
  DrawText(g, ItemName(id), RectF(area.X, y, area.Width, 64), 26, true, kWhite, StringAlignmentNear,
           StringAlignmentNear);
  y += 70;
  if (id != 0xFFFF && id >= kSaveItemCount) {
    DrawText(g, L"The game uses this entry itself. It is kept as it is.", RectF(area.X, y, area.Width, 60), 20,
             false, Color(255, 205, 228, 250), StringAlignmentNear, StringAlignmentNear, false);
    return;
  }
  DrawButton(g, RectF(area.X, y, 215, 50), id == 0xFFFF ? L"ADD ITEM" : L"CHANGE ITEM", 21, [] {
    const uint16_t current = SaveU16(SlotOffset(g_save.girl, g_save.slot));
    g_save.picker = true;
    g_save.picker_category = std::max(0, ItemCategory(current));
    g_save.picker_page = 0;
  });
  if (id != 0xFFFF)
    DrawButton(g, RectF(area.X + 235, y, 215, 50), L"REMOVE", 21, [girl, slot] { ClearSlot(girl, slot); });
  y += 70;
  if (id == 0xFFFF) return;
  if (slot >= kInventorySlots) {
    DrawText(g, L"Slots 49-51 do not show in game. Use REPAIR to move this item into slots 1-48.",
             RectF(area.X, y, area.Width, 60), 19, true, Color(255, 255, 170, 170), StringAlignmentNear,
             StringAlignmentNear, false);
    return;
  }
  const uint8_t state = SaveU8(at + 4);
  const int category = ItemCategory(id);
  const auto label = [&](const wchar_t* text) {
    DrawText(g, text, RectF(area.X, y, 150, 50), 21, true, kWhite, StringAlignmentNear);
  };
  label(L"State");
  DrawSelector(g, RectF(area.X + 150, y, area.Width - 150, 50), StateName(state), [girl, slot, state, category](int d) {
    // In inventory -> worn (if it can be worn) -> wrapped present -> ...
    std::vector<uint8_t> options = {0};
    if (category >= 0) options.push_back(uint8_t(2 + category));
    options.push_back(state >= 10 && state <= 19 ? state : uint8_t(19));
    if (std::find(options.begin(), options.end(), state) == options.end()) options.insert(options.begin(), state);
    auto it = std::find(options.begin(), options.end(), state);
    const int index = (int(it - options.begin()) + d + int(options.size())) % int(options.size());
    SetSlotState(girl, slot, options[size_t(index)]);
  });
  y += 62;
  if (state >= 10 && state <= 19) {
    label(L"From");
    DrawSelector(g, RectF(area.X + 150, y, area.Width - 150, 50), kGiverNames[state - 10], [at, state](int d) {
      SetSaveU8(at + 4, uint8_t(10 + (state - 10 + d + 10) % 10));
    });
    y += 62;
  }
  const uint16_t wrapping = SaveU16(at + 6);
  label(L"Wrapping");
  const std::wstring wrap_name = wrapping == 0 ? std::wstring(L"None")
                                 : wrapping >= kWrappingFirst && wrapping <= kWrappingLast
                                     ? L"Paper " + std::to_wstring(wrapping - kWrappingFirst + 1)
                                     : L"Other (" + std::to_wstring(wrapping) + L")";
  DrawSelector(g, RectF(area.X + 150, y, area.Width - 150, 50), wrap_name, [at, wrapping](int d) {
    // None, Paper 1..50 (an unknown value steps into that range).
    const int count = kWrappingLast - kWrappingFirst + 2;
    int index = wrapping == 0 ? 0 : wrapping >= kWrappingFirst && wrapping <= kWrappingLast
                                        ? wrapping - kWrappingFirst + 1 : 0;
    index = (index + d + count) % count;
    SetSaveU16(at + 6, index == 0 ? 0 : uint16_t(kWrappingFirst + index - 1));
  });
  y += 62;
  label(L"Amount");
  DrawNumberBox(g, RectF(area.X + 150, y, 180, 50), 100, SaveU16(at + 2), 65535,
                [at](uint32_t v) { SetSaveU16(at + 2, uint16_t(v)); });
  DrawText(g, L"Used by a few items (camera, film).", RectF(area.X + 340, y, area.Width - 340, 50), 17, false,
           Color(255, 205, 228, 250), StringAlignmentNear, StringAlignmentCenter, false);
}

void PaintSaveGirls(Graphics& g) {
  const int girl = g_save.girl;
  DrawPanel(g, RectF(40, 130, 520, 660));
  DrawSelector(g, RectF(70, 152, 460, 62), kGirlNames[girl], [](int d) {
    g_save.girl = (g_save.girl + d + kGirlCount) % kGirlCount;
    g_save.slot = -1;
  });
  const size_t money_at = kMoneyOffset + size_t(girl) * 4;
  const uint32_t money = SaveU32(money_at);
  DrawText(g, L"Money", RectF(70, 236, 180, 56), 26, true, kWhite, StringAlignmentNear);
  DrawNumberBox(g, RectF(270, 236, 260, 56), 1, money, kMoneyMax,
                [money_at](uint32_t v) { SetSaveU32(money_at, v); });
  if (money >= 99999999)
    DrawText(g, L"99,999,999 can crash the game: lower it.", RectF(70, 294, 460, 30), 18, true,
             Color(255, 255, 170, 170), StringAlignmentNear);
  else
    DrawText(g, L"Up to 9,999,999 when you type a new amount.", RectF(70, 294, 460, 30), 17, false,
             Color(255, 205, 228, 250), StringAlignmentNear, StringAlignmentCenter, false);
  Pen line(Color(90, 160, 210, 255), 1.5f);
  g.DrawLine(&line, 70.0f, 334.0f, 530.0f, 334.0f);
  PaintSlotDetails(g, RectF(70, 350, 460, 430));

  // Slots 1-48 are shared: the game fills them in the order items are
  // acquired, so categories are mixed. Show one category at a time (with the
  // real slot numbers); anything that is not a normal item is listed under
  // ITEMS so nothing is hidden. Slots 49-51 are reserved; items there (from
  // older editors) are listed so they can be moved in.
  DrawPanel(g, RectF(580, 130, 980, 660));
  std::vector<int> listed[3];
  int free_slot = -1, free_count = 0;
  for (int slot = 0; slot < kSlotCount; ++slot) {
    const uint16_t id = SaveU16(SlotOffset(girl, slot));
    if (slot >= kInventorySlots && !IsNormalItem(id)) continue;
    if (id == 0xFFFF) {
      ++free_count;
      if (free_slot < 0) free_slot = slot;
      continue;
    }
    const int category = ItemCategory(id);
    listed[category < 0 ? 2 : category].push_back(slot);
  }
  DrawText(g, std::wstring(kGirlNames[girl]) + L"'s inventory", RectF(610, 140, 330, 40), 24, true, kWhite,
           StringAlignmentNear);
  if (InventoryNeedsRepair(girl)) {
    DrawButton(g, RectF(610, 178, 150, 32), L"REPAIR", 16, [girl] {
      const int left = RepairInventory(girl);
      if (left > 0)
        SaveNote(std::to_wstring(left) + (left == 1 ? L" item does" : L" items do") +
                 L" not fit in slots 1-48. Remove items, then REPAIR again.", true);
      else
        SaveNote(L"Inventory repaired.");
    });
    DrawText(g, L"Needs repair", RectF(770, 176, 170, 34), 16, true, Color(255, 255, 170, 170),
             StringAlignmentNear, StringAlignmentCenter, false);
  } else {
    DrawText(g, std::to_wstring(free_count) + L" of 48 slots free", RectF(610, 176, 330, 30), 17, false,
             Color(255, 205, 228, 250), StringAlignmentNear, StringAlignmentCenter, false);
  }
  const wchar_t* tab_names[3] = {L"SWIMSUITS", L"ACCESSORIES", L"ITEMS"};
  for (int i = 0; i < 3; ++i)
    DrawButton(g, RectF(950.0f + 198.0f * float(i), 146, 190, 50),
               std::wstring(tab_names[i]) + L" (" + std::to_wstring(listed[i].size()) + L")", 17, [i] {
                 g_save.inventory_tab = i;
               }, g_save.inventory_tab == i ? ButtonStyle::kSelected : ButtonStyle::kUnselected);
  const int tab = g_save.inventory_tab;
  std::vector<int> rows = listed[tab];
  rows.push_back(-1);  // the "+ ADD" entry
  for (size_t index = 0; index < rows.size() && index < 3 * 17; ++index) {
    const int slot = rows[index];
    const int column = int(index) / 17, row = int(index) % 17;
    const RectF r(600.0f + 316.0f * float(column), 214.0f + 33.0f * float(row), 306, 31);
    if (slot < 0) {
      const wchar_t* add_names[3] = {L"+ ADD SWIMSUIT", L"+ ADD ACCESSORY", L"+ ADD ITEM"};
      if (free_slot < 0) {
        DrawText(g, L"Inventory full", RectF(r.X + 46, r.Y, r.Width - 50, r.Height), 17, true,
                 Color(160, 205, 228, 250), StringAlignmentNear, StringAlignmentCenter, false);
        break;
      }
      const int hit = AddHit(r, [free_slot, tab] {
        g_save.slot = free_slot;
        g_save.picker = true;
        g_save.picker_category = tab;
        g_save.picker_page = 0;
      });
      if (hit == g_hover) {
        GraphicsPath path;
        RoundedRect(path, r, 10);
        SolidBrush fill(Color(90, 255, 255, 255));
        g.FillPath(&fill, &path);
      }
      DrawText(g, add_names[tab], RectF(r.X + 46, r.Y, r.Width - 50, r.Height), 17, true, kLime,
               StringAlignmentNear, StringAlignmentCenter, false);
      break;
    }
    const size_t at = SlotOffset(girl, slot);
    const uint16_t id = SaveU16(at);
    const uint8_t state = SaveU8(at + 4);
    const int hit = AddHit(r, [slot] { g_save.slot = slot; g_save.picker = false; });
    const bool selected = g_save.slot == slot;
    if (selected || hit == g_hover) {
      GraphicsPath path;
      RoundedRect(path, r, 10);
      SolidBrush fill(selected ? Color(200, 40, 140, 210) : Color(90, 255, 255, 255));
      g.FillPath(&fill, &path);
    }
    const wchar_t* tag = slot >= kInventorySlots          ? L"hidden"
                         : state >= 2 && state <= 4      ? L"worn"
                         : state >= 10 && state <= 19    ? L"gift"
                                                         : L"";
    DrawText(g, std::to_wstring(slot + 1), RectF(r.X + 4, r.Y, 34, r.Height), 16, true,
             Color(255, 160, 210, 255), StringAlignmentFar, StringAlignmentCenter, false);
    const float tag_width = *tag ? (slot >= kInventorySlots ? 60.0f : 46.0f) : 0.0f;
    DrawSingleLine(g, ItemName(id), RectF(r.X + 46, r.Y, r.Width - 50 - tag_width, r.Height), 17, id != 0xFFFF,
                   id == 0xFFFF ? Color(160, 205, 228, 250) : kWhite);
    if (*tag)
      DrawText(g, tag, RectF(r.X + r.Width - tag_width - 4, r.Y, tag_width, r.Height), 14, true,
               Color(255, 255, 210, 90), StringAlignmentFar, StringAlignmentCenter, false);
  }
}

// ---- item picker (for the selected slot)

std::vector<uint16_t> PickerItems(int category) {
  std::vector<uint16_t> ids;
  const int first = category == 0 ? 1 : category == 1 ? 312 : 488;
  const int last = category == 0 ? 311 : category == 1 ? 487 : kSaveItemCount - 1;
  for (int id = first; id <= last; ++id) ids.push_back(uint16_t(id));
  return ids;
}

void DrawItemPickerOverlay(Graphics& g) {
  if (!g_save.picker || g_save.slot < 0) return;
  g_hits.clear();
  const RectF everywhere(-4000, -4000, 9600, 8900);
  AddHit(everywhere, [] { g_save.picker = false; });
  SolidBrush dim(Color(150, 4, 18, 44));
  g.FillRectangle(&dim, everywhere);
  const RectF card(80, 70, 1440, 760);
  AddHit(card, [] {});
  GraphicsPath path;
  RoundedRect(path, card, 36);
  SolidBrush fill(Color(245, 8, 36, 84));
  g.FillPath(&fill, &path);
  Pen border(Color(220, 140, 210, 255), 3.0f);
  g.DrawPath(&border, &path);
  DrawText(g, L"Choose an item for slot " + std::to_wstring(g_save.slot + 1), RectF(130, 92, 700, 56), 32, true,
           kWhite, StringAlignmentNear);
  const wchar_t* tabs[3] = {L"SWIMSUITS", L"ACCESSORIES", L"ITEMS"};
  for (int i = 0; i < 3; ++i)
    DrawButton(g, RectF(840.0f + 220.0f * float(i), 92, 205, 56), tabs[i], 21, [i] {
      g_save.picker_category = i;
      g_save.picker_page = 0;
    }, g_save.picker_category == i ? ButtonStyle::kSelected : ButtonStyle::kUnselected);
  const auto ids = PickerItems(g_save.picker_category);
  constexpr int kColumns = 3, kRows = 14, kPerPage = kColumns * kRows;
  const int pages = (int(ids.size()) + kPerPage - 1) / kPerPage;
  g_save.picker_page = std::clamp(g_save.picker_page, 0, pages - 1);
  const uint16_t current = SaveU16(SlotOffset(g_save.girl, g_save.slot));
  for (int i = 0; i < kPerPage; ++i) {
    const size_t index = size_t(g_save.picker_page * kPerPage + i);
    if (index >= ids.size()) break;
    const uint16_t id = ids[index];
    const RectF r(120.0f + 455.0f * float(i / kRows), 166.0f + 38.0f * float(i % kRows), 445, 34);
    const int hit = AddHit(r, [id] {
      SetSlotItem(g_save.girl, g_save.slot, id);
      g_save.picker = false;
      // Show the slot where it now belongs (e.g. an accessory changed to a swimsuit).
      g_save.inventory_tab = std::max(0, ItemCategory(id));
    });
    if (hit == g_hover || id == current) {
      GraphicsPath item_path;
      RoundedRect(item_path, r, 10);
      SolidBrush item_fill(id == current ? Color(200, 40, 140, 210) : Color(90, 255, 255, 255));
      g.FillPath(&item_fill, &item_path);
    }
    DrawSingleLine(g, kSaveItemNames[id], RectF(r.X + 12, r.Y, r.Width - 16, r.Height), 18, true, kWhite);
  }
  DrawSelector(g, RectF(560, 714, 480, 62),
               L"Page " + std::to_wstring(g_save.picker_page + 1) + L" of " + std::to_wstring(pages),
               [pages](int d) { g_save.picker_page = (g_save.picker_page + d + pages) % pages; });
  DrawButton(g, RectF(1180, 714, 280, 62), L"CANCEL", 26, [] { g_save.picker = false; });
}

// ---- collections

std::vector<uint16_t> CollectionIds(int category) {
  std::vector<uint16_t> ids;
  if (category == 0) for (uint16_t id = 1; id <= 311; ++id) ids.push_back(id);
  if (category == 1) for (uint16_t id = 312; id <= 487; ++id) ids.push_back(id);
  if (category == 2) ids.assign(std::begin(kSaveCollectionItems), std::end(kSaveCollectionItems));
  return ids;
}

// Per girl 2 bits: 0 locked, 1 known, 3 unlocked (2 is kept as found).
size_t CollectionByte(uint16_t id, int girl) {
  return kCollectionOffset + size_t(id) * 4 + size_t(girl < 4 ? 3 : girl < 8 ? 2 : 1);
}
int CollectionStatus(uint16_t id, int girl) { return (SaveU8(CollectionByte(id, girl)) >> ((girl % 4) * 2)) & 3; }
void SetCollectionStatus(uint16_t id, int girl, int status) {
  const size_t at = CollectionByte(id, girl);
  const int shift = (girl % 4) * 2;
  SetSaveU8(at, uint8_t((SaveU8(at) & ~(3 << shift)) | (status << shift)));
}
int NextCollectionStatus(int status, int d) {
  static const int order[3] = {0, 1, 3};
  int index = status == 3 ? 2 : status == 1 ? 1 : 0;
  return order[(index + d + 3) % 3];
}

void DrawCollectionMark(Graphics& g, const RectF& r, int status) {
  const float size = 26;
  const RectF dot(r.X + (r.Width - size) / 2, r.Y + (r.Height - size) / 2, size, size);
  if (status == 3) {
    SolidBrush fill(kLime);
    g.FillEllipse(&fill, dot);
    Pen border(kGreen, 2.0f);
    g.DrawEllipse(&border, dot);
  } else if (status == 1 || status == 2) {
    Pen border(Color(255, 255, 210, 90), 3.0f);
    g.DrawEllipse(&border, dot);
  } else {
    Pen border(Color(110, 205, 228, 250), 2.0f);
    g.DrawEllipse(&border, dot);
  }
}

void PaintSaveCollections(Graphics& g) {
  DrawPanel(g, RectF(40, 130, 1520, 660));
  const wchar_t* tabs[3] = {L"SWIMSUITS", L"ACCESSORIES", L"ITEMS"};
  for (int i = 0; i < 3; ++i)
    DrawButton(g, RectF(70.0f + 220.0f * float(i), 148, 205, 52), tabs[i], 21, [i] {
      g_save.category = i;
      g_save.page = 0;
    }, g_save.category == i ? ButtonStyle::kSelected : ButtonStyle::kUnselected);
  const auto ids = CollectionIds(g_save.category);
  DrawButton(g, RectF(1060, 148, 230, 52), L"UNLOCK ALL", 21, [ids] {
    for (uint16_t id : ids)
      for (int girl = 0; girl < kGirlCount; ++girl) SetCollectionStatus(id, girl, 3);
  });
  DrawButton(g, RectF(1310, 148, 220, 52), L"LOCK ALL", 21, [ids] {
    for (uint16_t id : ids)
      for (int girl = 0; girl < kGirlCount; ++girl) SetCollectionStatus(id, girl, 0);
  });
  constexpr int kRows = 13;
  const int pages = (int(ids.size()) + kRows - 1) / kRows;
  g_save.page = std::clamp(g_save.page, 0, pages - 1);
  const float name_x = 70, first_x = 590, column_w = 104, header_y = 214, row_y = 262, row_h = 37;
  for (int girl = 0; girl < kGirlCount; ++girl) {
    const RectF r(first_x + column_w * float(girl), header_y, column_w - 6, 42);
    const int hit = AddHit(r, [ids, girl] {
      // Whole column: unlock all, or lock all when everything is unlocked.
      bool all = true;
      for (uint16_t id : ids) all = all && CollectionStatus(id, girl) == 3;
      for (uint16_t id : ids) SetCollectionStatus(id, girl, all ? 0 : 3);
    });
    if (hit == g_hover) {
      GraphicsPath path;
      RoundedRect(path, r, 10);
      SolidBrush fill(Color(90, 255, 255, 255));
      g.FillPath(&fill, &path);
    }
    DrawText(g, kGirlNames[girl], r, 18, true, kWhite);
  }
  for (int row = 0; row < kRows; ++row) {
    const size_t index = size_t(g_save.page * kRows + row);
    if (index >= ids.size()) break;
    const uint16_t id = ids[index];
    const float y = row_y + row_h * float(row);
    if (row % 2 == 0) {
      SolidBrush band(Color(40, 160, 210, 255));
      g.FillRectangle(&band, name_x - 10, y, first_x + column_w * kGirlCount - name_x, row_h);
    }
    DrawSingleLine(g, kSaveItemNames[id], RectF(name_x, y, first_x - name_x - 10, row_h), 18, true, kWhite);
    for (int girl = 0; girl < kGirlCount; ++girl) {
      const RectF cell(first_x + column_w * float(girl), y, column_w - 6, row_h);
      const int status = CollectionStatus(id, girl);
      const int hit = AddHit(cell, [id, girl, status] { SetCollectionStatus(id, girl, NextCollectionStatus(status, +1)); },
                             [id, girl, status] { SetCollectionStatus(id, girl, NextCollectionStatus(status, -1)); });
      if (hit == g_hover) {
        SolidBrush glow(Color(70, 255, 255, 255));
        g.FillRectangle(&glow, cell);
      }
      DrawCollectionMark(g, cell, status);
    }
  }
  DrawSelector(g, RectF(70, 752 - 6, 420, 50),
               L"Page " + std::to_wstring(g_save.page + 1) + L" of " + std::to_wstring(pages),
               [pages](int d) { g_save.page = (g_save.page + d + pages) % pages; });
  // Legend.
  const float lx = 560, ly = 746;
  DrawCollectionMark(g, RectF(lx, ly, 40, 50), 0);
  DrawText(g, L"Locked", RectF(lx + 42, ly, 120, 50), 18, true, kWhite, StringAlignmentNear);
  DrawCollectionMark(g, RectF(lx + 150, ly, 40, 50), 1);
  DrawText(g, L"Known (empty star)", RectF(lx + 192, ly, 230, 50), 18, true, kWhite, StringAlignmentNear);
  DrawCollectionMark(g, RectF(lx + 420, ly, 40, 50), 3);
  DrawText(g, L"Unlocked", RectF(lx + 462, ly, 140, 50), 18, true, kWhite, StringAlignmentNear);
  DrawText(g, L"Click a mark to change it, right-click to go back. Click a name to set her whole column.",
           RectF(lx + 600, ly, 1530 - lx - 600, 50), 16, false, Color(255, 205, 228, 250), StringAlignmentNear,
           StringAlignmentCenter, false);
}

// ---- general

void PaintSaveGeneral(Graphics& g) {
  DrawPanel(g, RectF(140, 130, 1320, 660));
  float y = 170;
  const auto row = [&](const wchar_t* title, const std::wstring& text) {
    DrawText(g, title, RectF(190, y, 300, 56), 26, true, kWhite, StringAlignmentNear);
    DrawText(g, text, RectF(500, y, 920, 56), 22, false, Color(255, 225, 238, 255), StringAlignmentNear,
             StringAlignmentCenter, false);
    y += 76;
  };
  row(L"Profile", SaveProfileName());
  row(L"File", g_save.file.wstring());
  row(L"Source", g_save.recomp_save ? L"The save the recomp uses" : L"A file you chose");
  const uint32_t ms = SaveU32(kPlayTimeOffset);
  const uint32_t hours = ms / 3600000, minutes = ms / 60000 % 60, seconds = ms / 1000 % 60, rest = ms % 1000;
  DrawText(g, L"Play time", RectF(190, y, 300, 56), 26, true, kWhite, StringAlignmentNear);
  const auto set_time = [rest](uint32_t h, uint32_t m, uint32_t s) {
    const uint64_t total = (uint64_t(h) * 3600 + uint64_t(m) * 60 + s) * 1000 + rest;
    SetSaveU32(kPlayTimeOffset, uint32_t(std::min<uint64_t>(total, 0xFFFFFFFFull)));
  };
  DrawNumberBox(g, RectF(500, y, 170, 56), 2, hours, 1193,
                [minutes, seconds, set_time](uint32_t v) { set_time(v, minutes, seconds); });
  DrawText(g, L"h", RectF(676, y, 40, 56), 24, true, kWhite, StringAlignmentNear);
  DrawNumberBox(g, RectF(720, y, 120, 56), 3, minutes, 59,
                [hours, seconds, set_time](uint32_t v) { set_time(hours, v, seconds); });
  DrawText(g, L"min", RectF(846, y, 60, 56), 24, true, kWhite, StringAlignmentNear);
  DrawNumberBox(g, RectF(910, y, 120, 56), 4, seconds, 59,
                [hours, minutes, set_time](uint32_t v) { set_time(hours, minutes, v); });
  DrawText(g, L"s", RectF(1036, y, 40, 56), 24, true, kWhite, StringAlignmentNear);
  y += 96;
  DrawText(g,
           L"Changes stay in the editor until you press SAVE, which writes them over this file. "
           L"BACKUP SAVE... copies all your saves, photos and achievements to a folder you choose first. "
           L"The launcher also backs up your saves to the save-backup folder every time it opens.",
           RectF(190, y, 1220, 140), 21, false, Color(255, 205, 228, 250), StringAlignmentNear, StringAlignmentNear,
           false);
}

// ---- INFORMATION guide

enum class GuideKind { kHeading, kText, kBullet, kSubBullet };
struct GuideLine {
  GuideKind kind;
  const wchar_t* text;
};

const GuideLine kSaveGuide[] = {
    {GuideKind::kHeading, L"Before you start"},
    {GuideKind::kBullet, L"Changes stay in the editor until you press SAVE. Leaving, discarding or closing the launcher "
                         L"without saving leaves your save as it was."},
    {GuideKind::kBullet, L"The launcher already backs up your saves to the save-backup folder each time it opens. For "
                         L"an extra copy, press BACKUP SAVE... before editing."},
    {GuideKind::kBullet, L"Close the game before you save. While it's running, the editor won't write to the save the "
                         L"recomp uses."},
    {GuideKind::kHeading, L"Buttons along the bottom"},
    {GuideKind::kBullet, L"BACK: returns to the launcher's main page. If you have unsaved changes, it asks whether to "
                         L"discard them."},
    {GuideKind::kBullet, L"CHOOSE FILE...: opens a different ups.dat, for example from a backup or a save extracted "
                         L"from a console. The editor opens the save your recomp uses automatically."},
    {GuideKind::kBullet, L"BACKUP SAVE...: copies all your saves, photos and achievements to a dated folder in a "
                         L"location you choose. It doesn't change anything."},
    {GuideKind::kBullet, L"DISCARD: appears when you have unsaved changes. It undoes every change since you last saved."},
    {GuideKind::kBullet, L"INFORMATION: opens this guide."},
    {GuideKind::kBullet, L"SAVE: turns green when you have unsaved changes. It writes your changes over the open save "
                         L"file."},
    {GuideKind::kHeading, L"Tabs along the top"},
    {GuideKind::kBullet, L"GIRLS: each girl's money and inventory."},
    {GuideKind::kBullet, L"COLLECTIONS: which swimsuits, accessories and items each girl has unlocked in her "
                         L"collection."},
    {GuideKind::kBullet, L"GENERAL: the profile name, the file being edited, and total play time."},
    {GuideKind::kHeading, L"GIRLS tab"},
    {GuideKind::kBullet, L"Use the arrows beside the name to switch girls."},
    {GuideKind::kBullet, L"Money: click the box, type an amount and press Enter (or Tab). Esc cancels. Amounts are "
                         L"capped at 9,999,999, because 99,999,999 can crash the game."},
    {GuideKind::kBullet, L"Inventory: SWIMSUITS, ACCESSORIES and ITEMS each show their part of the girl's inventory. "
                         L"The number in brackets is how many items she has in that category. The numbers beside each "
                         L"item are its real slot in the save."},
    {GuideKind::kSubBullet, L"The game has 48 inventory slots per girl, shared between all three categories. The "
                            L"count under her name shows how many are free."},
    {GuideKind::kBullet, L"Adding an item: click \"+ ADD ...\" at the end of a list and pick an item. If the list "
                         L"ends with \"Inventory full\", remove something first."},
    {GuideKind::kBullet, L"Changing an item: click it, then CHANGE ITEM. If you pick an item from another category, "
                         L"it moves to that category's tab."},
    {GuideKind::kBullet, L"REMOVE: clears the selected slot."},
    {GuideKind::kBullet, L"State:"},
    {GuideKind::kSubBullet, L"In inventory: owned, not in use."},
    {GuideKind::kSubBullet, L"Worn: she's wearing it. Wearing one item takes off the item she was wearing in that "
                            L"category."},
    {GuideKind::kSubBullet, L"Present: still a wrapped gift. \"From\" chooses who gave it."},
    {GuideKind::kBullet, L"Wrapping: the gift paper. It stays on the item after the present is opened. None is fine "
                         L"for items you add."},
    {GuideKind::kBullet, L"Amount: only a few items use it, such as the camera and film. Leave it at 0 otherwise."},
    {GuideKind::kBullet, L"REPAIR: appears next to \"Needs repair\" when items sit in hidden slots 49-51 (older "
                         L"editors put them there) or when item order is broken."},
    {GuideKind::kSubBullet, L"It moves hidden items into free slots and fixes the order."},
    {GuideKind::kSubBullet, L"If her inventory is full, remove some items and press REPAIR again."},
    {GuideKind::kSubBullet, L"Items marked \"hidden\" don't appear in game until they're repaired."},
    {GuideKind::kHeading, L"COLLECTIONS tab"},
    {GuideKind::kBullet, L"Choose SWIMSUITS, ACCESSORIES or ITEMS, then use the Page arrows at the bottom to scroll."},
    {GuideKind::kBullet, L"Each row is an item and each column is a girl. Click a mark to change it; right-click to "
                         L"go back a step."},
    {GuideKind::kSubBullet, L"Locked: not in her collection."},
    {GuideKind::kSubBullet, L"Known: shown as an empty star."},
    {GuideKind::kSubBullet, L"Unlocked: available in her collection."},
    {GuideKind::kBullet, L"Click a girl's name to unlock her whole column. Click it again to lock it."},
    {GuideKind::kBullet, L"UNLOCK ALL and LOCK ALL change every item in the current category for every girl."},
    {GuideKind::kHeading, L"GENERAL tab"},
    {GuideKind::kBullet, L"Shows the profile and the file being edited."},
    {GuideKind::kBullet, L"Play time can be changed in hours, minutes and seconds."},
};

constexpr float kGuideWheelStep = 90, kGuidePageStep = 300;
float g_guide_max_scroll = 0;

void ScrollSaveGuide(float delta) {
  g_save.guide_scroll = std::clamp(g_save.guide_scroll + delta, 0.0f, g_guide_max_scroll);
}

void DrawSaveGuideOverlay(Graphics& g) {
  if (!g_save.guide) return;
  g_hits.clear();
  const RectF everywhere(-4000, -4000, 9600, 8900);
  AddHit(everywhere, [] { g_save.guide = false; });
  SolidBrush dim(Color(150, 4, 18, 44));
  g.FillRectangle(&dim, everywhere);
  const RectF card(80, 40, 1440, 820);
  AddHit(card, [] {});
  GraphicsPath path;
  RoundedRect(path, card, 36);
  SolidBrush fill(Color(245, 8, 36, 84));
  g.FillPath(&fill, &path);
  Pen border(Color(220, 140, 210, 255), 3.0f);
  g.DrawPath(&border, &path);
  DrawText(g, L"SAVE EDITOR GUIDE", RectF(130, 62, 800, 60), 36, true, kWhite, StringAlignmentNear);
  DrawButton(g, RectF(1230, 64, 240, 58), L"CLOSE", 26, [] { g_save.guide = false; });

  // Lay out the text, then draw the part inside the view.
  const RectF view(130, 140, 1290, 690);
  FontFamily family(L"Segoe UI");
  Font heading(&family, 27, FontStyleBold, UnitPixel), body(&family, 21, FontStyleRegular, UnitPixel);
  StringFormat format;
  format.SetAlignment(StringAlignmentNear);
  format.SetLineAlignment(StringAlignmentNear);
  struct Placed { const GuideLine* line; RectF rect; };
  std::vector<Placed> placed;
  float y = 0;
  for (const GuideLine& line : kSaveGuide) {
    const bool is_heading = line.kind == GuideKind::kHeading;
    if (is_heading && y > 0) y += 22;
    const float indent = line.kind == GuideKind::kBullet ? 34.0f : line.kind == GuideKind::kSubBullet ? 76.0f : 0.0f;
    const float width = view.Width - 40 - indent;
    RectF bounds;
    g.MeasureString(line.text, -1, is_heading ? &heading : &body, RectF(0, 0, width, 4000), &format, &bounds);
    placed.push_back({&line, RectF(indent, y, width, bounds.Height + 2)});
    y += bounds.Height + (is_heading ? 10.0f : 8.0f);
  }
  g_guide_max_scroll = std::max(0.0f, y - view.Height);
  g_save.guide_scroll = std::clamp(g_save.guide_scroll, 0.0f, g_guide_max_scroll);
  const float top = view.Y - g_save.guide_scroll;
  g.SetClip(view);
  for (const Placed& p : placed) {
    const RectF r(view.X + p.rect.X, top + p.rect.Y, p.rect.Width, p.rect.Height);
    if (r.Y + r.Height < view.Y || r.Y > view.Y + view.Height) continue;
    switch (p.line->kind) {
      case GuideKind::kHeading:
        DrawText(g, p.line->text, r, 27, true, Color(255, 160, 210, 255), StringAlignmentNear, StringAlignmentNear);
        break;
      case GuideKind::kBullet:
      case GuideKind::kSubBullet: {
        const bool sub = p.line->kind == GuideKind::kSubBullet;
        DrawText(g, sub ? L"–" : L"•", RectF(r.X - 26, r.Y, 24, 30), 21, true, sub ? Color(255, 205, 228, 250) : kLime,
                 StringAlignmentNear, StringAlignmentNear, false);
        DrawText(g, p.line->text, RectF(r.X, r.Y, r.Width, r.Height + 4), 21, false,
                 sub ? Color(255, 225, 238, 255) : kWhite, StringAlignmentNear, StringAlignmentNear, false);
        break;
      }
      case GuideKind::kText:
        DrawText(g, p.line->text, r, 21, false, kWhite, StringAlignmentNear, StringAlignmentNear, false);
        break;
    }
  }
  g.ResetClip();

  // Scroll bar (the mouse wheel and arrow keys scroll; the arrows here too).
  if (g_guide_max_scroll > 0) {
    const RectF track(1462, 200, 12, 570);
    SolidBrush track_brush(Color(70, 160, 210, 255));
    g.FillRectangle(&track_brush, track);
    const float thumb_h = std::max(50.0f, track.Height * view.Height / (view.Height + g_guide_max_scroll));
    const float thumb_y = track.Y + (track.Height - thumb_h) * (g_save.guide_scroll / g_guide_max_scroll);
    GraphicsPath thumb;
    RoundedRect(thumb, RectF(track.X - 2, thumb_y, track.Width + 4, thumb_h), 8);
    SolidBrush thumb_brush(Color(230, 200, 230, 255));
    g.FillPath(&thumb_brush, &thumb);
    const RectF up(1443, 140, 50, 50), down(1443, 780, 50, 50);
    const int up_id = AddHit(up, [] { ScrollSaveGuide(-kGuidePageStep); });
    const int down_id = AddHit(down, [] { ScrollSaveGuide(kGuidePageStep); });
    for (auto [rect, id] : {std::pair{up, up_id}, std::pair{down, down_id}}) {
      if (id == g_hover) {
        SolidBrush glow(Color(70, 255, 255, 255));
        g.FillEllipse(&glow, rect);
      }
    }
    DrawText(g, L"▲", up, 22, true, kWhite);
    DrawText(g, L"▼", down, 22, true, kWhite);
  }
}

void PaintSaveEditor(Graphics& g) {
  DrawLogo(g, 250);
  DrawText(g, L"SAVE EDITOR", RectF(300, 46, 520, 56), 42, true, kWhite, StringAlignmentNear);
  if (!g_save.data.empty()) {
    const auto tab = [](bool selected) { return selected ? ButtonStyle::kSelected : ButtonStyle::kUnselected; };
    DrawButton(g, RectF(880, 44, 220, 62), L"GIRLS", 24, [] { g_save.tab = SaveTab::kGirls; },
               tab(g_save.tab == SaveTab::kGirls));
    DrawButton(g, RectF(1110, 44, 220, 62), L"COLLECTIONS", 22, [] { g_save.tab = SaveTab::kCollections; },
               tab(g_save.tab == SaveTab::kCollections));
    DrawButton(g, RectF(1340, 44, 220, 62), L"GENERAL", 24, [] { g_save.tab = SaveTab::kGeneral; },
               tab(g_save.tab == SaveTab::kGeneral));
    switch (g_save.tab) {
      case SaveTab::kGirls: PaintSaveGirls(g); break;
      case SaveTab::kCollections: PaintSaveCollections(g); break;
      case SaveTab::kGeneral: PaintSaveGeneral(g); break;
    }
  } else {
    DrawPanel(g, RectF(240, 260, 1120, 300));
    DrawText(g, g_save.error.empty() ? std::wstring(L"No save is open.") : g_save.error, RectF(290, 280, 1020, 260),
             28, true, kWhite);
  }
  // Bottom bar.
  DrawButton(g, RectF(40, 812, 220, 76), L"‹  BACK", 30, LeaveSaveEditor);
  DrawButton(g, RectF(276, 812, 260, 76), L"CHOOSE FILE...", 23, ChooseOtherSave);
  DrawButton(g, RectF(552, 812, 260, 76), L"BACKUP SAVE...", 23, BackupSaveTo);
  // INFORMATION fills the space up to SAVE; DISCARD takes the left part of it
  // while there are unsaved changes.
  const bool dirty = SaveDirty();
  float info_x = 828;
  if (dirty) {
    DrawButton(g, RectF(828, 812, 200, 76), L"DISCARD", 23, [] {
      g_save.data = g_save.original;
      g_number.key = -1;
      SaveNote(L"Changes discarded.");
    });
    info_x = 1044;
  }
  DrawButton(g, RectF(info_x, 812, 1294 - info_x, 76), L"INFORMATION", 23, [] {
    g_save.guide = true;
    g_save.picker = false;
    g_number.key = -1;
  });
  // Messages sit next to the title.
  std::wstring note = g_save.note;
  bool note_error = g_save.note_error;
  if (dirty && !note_error) note = L"Unsaved changes";
  if (note.empty() && !g_save.data.empty() && g_save.recomp_save && GameRunning()) {
    note = L"The game is running: close it to save.";
    note_error = true;
  }
  DrawText(g, note, RectF(592, 38, 276, 76), 18, true, note_error ? Color(255, 255, 170, 170) : kWhite,
           StringAlignmentNear, StringAlignmentCenter);
  if (!g_save.data.empty())
    DrawButton(g, RectF(1310, 812, 250, 76), L"SAVE", 32, [] { WriteSaveFile(); },
               dirty ? ButtonStyle::kAccent : ButtonStyle::kUnselected);
  DrawItemPickerOverlay(g);
  DrawSaveGuideOverlay(g);
}
