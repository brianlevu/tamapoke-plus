// In-memory NVS, persisted to a file so the pet survives between runs.
#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <map>
#include <string>
#include <vector>
#include <iterator>

typedef std::map<std::string, std::vector<uint8_t>> NvsStore;
inline NvsStore &nvs() { static NvsStore s; return s; }
inline int &nvsWriteBudget() { static int n = -1; return n; }
inline void nvsFailWritesAfter(int successfulWrites) { nvsWriteBudget() = successfulWrites; }
inline void nvsResumeWrites() { nvsWriteBudget() = -1; }
// A STALE HANDLE, as seen on a board: every write through an already-open
// Preferences fails until that object is end()ed and begin()ed again. The
// flag is per store, which is enough -- the firmware's own handles share it.
inline bool &nvsStale() { static bool s = false; return s; }
inline void nvsMakeHandlesStale() { nvsStale() = true; }
// A TRANSIENT refusal: the next n writes fail, whatever the handle, then
// writes work again.
inline int &nvsRefuseNext() { static int n = 0; return n; }
inline void nvsRefuseNextWrites(int n) { nvsRefuseNext() = n; }
inline bool nvsCanWrite() {
  if (nvsStale()) return false;
  if (nvsRefuseNext() > 0) { nvsRefuseNext()--; return false; }
  int &budget = nvsWriteBudget();
  if (budget < 0) return true;
  if (!budget) return false;
  budget--;
  return true;
}
void nvsLoad(const char *path);
void nvsSave(const char *path);

// NAMESPACES, as on a board. The save's namespace, "tamapoke", keeps its bare
// keys, so every existing save file and test reads exactly as before; any
// other namespace (the USB death record's "usbdeath") stores "ns/key". clear()
// and remove() stay inside their namespace, so WIPE here, as on a board,
// cannot touch another namespace -- and nothing in one can shadow the save.
#define NVS_SAVE_NS "tamapoke"
inline bool nvsKeyInNs(const std::string &key, const std::string &ns) {
  if (ns == NVS_SAVE_NS) return key.find('/') == std::string::npos;
  return key.size() > ns.size() && key.compare(0, ns.size(), ns) == 0 && key[ns.size()] == '/';
}

class Preferences {
  std::string ns_ = NVS_SAVE_NS;
  struct Store {
    Preferences &p;
    std::vector<uint8_t> &operator[](const char *k) { return p.raw()[p.key(k)]; }
    size_t count(const char *k) { return p.raw().count(p.key(k)); }
    NvsStore::iterator find(const char *k) { return p.raw().find(p.key(k)); }
    NvsStore::iterator end() { return p.raw().end(); }
  };
  NvsStore &raw() { return nvs(); }
public:
  Store kv{ *this };
  std::string key(const char *k) const { return ns_ == NVS_SAVE_NS ? std::string(k) : ns_ + "/" + k; }
  bool begin(const char *ns, bool = false) { ns_ = ns ? ns : NVS_SAVE_NS; nvsStale() = false; return true; }
  void end() {}
  // Returns false and erases nothing when the write is refused, as
  // Preferences::clear() does on a board (nvs_erase_all or nvs_commit failed).
  bool clear() {
    if (!nvsCanWrite()) return false;
    for (auto it = raw().begin(); it != raw().end();)
      it = nvsKeyInNs(it->first, ns_) ? raw().erase(it) : std::next(it);
    return true;
  }
  bool remove(const char *k) {
    if (!nvsCanWrite()) return false;
    return raw().erase(key(k)) != 0;
  }
  bool isKey(const char *k) { return kv.count(k) != 0; }

  template <typename T> size_t putT(const char *k, T v) {
    if (!nvsCanWrite()) return 0;
    std::vector<uint8_t> b(sizeof(T));
    memcpy(b.data(), &v, sizeof(T));
    kv[k] = b;
    return sizeof(T);
  }
  template <typename T> T getT(const char *k, T d) {
    auto it = kv.find(k);
    if (it == kv.end() || it->second.size() != sizeof(T)) return d;
    T v; memcpy(&v, it->second.data(), sizeof(T)); return v;
  }
  size_t putUChar(const char *k, uint8_t v) { return putT(k, v); }
  uint8_t getUChar(const char *k, uint8_t d = 0) { return getT(k, d); }
  size_t putChar(const char *k, int8_t v) { return putT(k, v); }
  int8_t getChar(const char *k, int8_t d = 0) { return getT(k, d); }
  size_t putBool(const char *k, bool v) { return putT(k, v); }
  bool getBool(const char *k, bool d = false) { return getT(k, d); }
  size_t putUInt(const char *k, uint32_t v) { return putT(k, v); }
  uint32_t getUInt(const char *k, uint32_t d = 0) { return getT(k, d); }
  size_t putShort(const char *k, int16_t v) { return putT(k, v); }
  int16_t getShort(const char *k, int16_t d = 0) { return getT(k, d); }
  size_t putUShort(const char *k, uint16_t v) { return putT(k, v); }
  uint16_t getUShort(const char *k, uint16_t d = 0) { return getT(k, d); }
  size_t putBytes(const char *k, const void *p, size_t n) {
    if (!nvsCanWrite()) return 0;
    const uint8_t *b = (const uint8_t *)p;
    kv[k] = std::vector<uint8_t>(b, b + n);
    return n;
  }
  // Size of a stored blob, 0 if absent. The firmware uses it to tell an
  // old, shorter record layout from the current one (see Party::begin).
  size_t getBytesLength(const char *k) {
    auto it = kv.find(k);
    return it == kv.end() ? 0 : it->second.size();
  }
  // MATCHES THE HARDWARE, which is not the obvious behaviour. Arduino's
  // Preferences::getBytes reads the stored length first and, if it is LARGER
  // than the caller's buffer, logs and returns 0 WITHOUT COPYING ANYTHING:
  //
  //     if (len > maxLen) { log_e("not enough space in buffer"); return 0; }
  //
  // This stub used to truncate instead -- copying the first n bytes -- which is
  // the friendlier behaviour and made a whole class of save loss invisible here.
  // Flashing a build with a SMALLER DEX_COUNT over a newer save leaves dexReg,
  // the badge arrays and eggByRegion at their zero initialiser on a real board,
  // while every test on this stub happily read a sane prefix and passed.
  size_t getBytes(const char *k, void *p, size_t n) {
    auto it = kv.find(k);
    if (it == kv.end()) return 0;
    if (it->second.size() > n) return 0;      // hardware copies nothing here
    memcpy(p, it->second.data(), it->second.size());
    return it->second.size();
  }
  size_t putString(const char *k, const char *v) {
    if (!nvsCanWrite()) return 0;
    kv[k] = std::vector<uint8_t>(v, v + strlen(v) + 1);
    return strlen(v) + 1;
  }
  size_t getString(const char *k, char *out, size_t n) {
    auto it = kv.find(k);
    if (it == kv.end()) { if (n) out[0] = 0; return 0; }
    size_t c = it->second.size() < n ? it->second.size() : n - 1;
    memcpy(out, it->second.data(), c);
    out[c ? c - 1 : 0] = 0;
    return c;
  }
};
