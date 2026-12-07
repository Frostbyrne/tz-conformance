/* tz-conformance reference oracle.
 *
 * Linked against the IANA tzcode localtime.c of ONE tzdb release (compiled with
 * -Dtime_tz=int64_t so every tz function is renamed tz_* and cannot collide with
 * glibc).  Serves the harness JSON-lines protocol on stdin/stdout.
 *
 *   oracle [ZONEINFO_DIR]     (default: the TZDIR compiled in by fetch_tzdb.sh)
 *
 * u2l: tzalloc(<dir>/<zone>) + localtime_rz -> tm_gmtoff, tm_zone, tm_isdst.
 * l2u: W = wall time as seconds since 1970-01-01T00:00 "local" (proleptic
 *      Gregorian).  The set of candidate instants {t : t + off(t) == W} is
 *      computed EXACTLY: off() only takes values in O = {UT offsets in the TZif
 *      type table} U {offsets observed near W}; for each o in O we test
 *      off(W - o) == o.
 *      - unique (1 candidate):  default = earlier = later = it
 *      - overlap (>=2):         earlier = min, later = max, default = earlier
 *      - gap (0 candidates):    find the transition instant T in
 *                               [W - max(O) - 1, W - min(O) + 1] by bisection on
 *                               sign(t + off(t) - W); ob = off(T-1), oa = off(T).
 *                               earlier = W - oa, later = W - ob  (RFC 9557 /
 *                               Temporal "earlier"/"later"), default = later
 *                               (Temporal "compatible" == Python fold=0 ==
 *                               java.time: shift forward by the gap length).
 *      Extra keys: "candidates", "kind" ("unique"|"overlap"|"gap"), and
 *      "mktime": what tzcode's own mktime_z returns for tm_isdst = -1 (purely
 *      informative; not used for scoring).
 */
#include "private.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>
#include <limits.h>

typedef long long ll;

/* ---------------- minimal JSON ---------------- */
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct J {
  int type;
  ll i; double d; int isint;
  char *s;
  struct J **kids; char **keys; int n, cap;
} J;
static const char *jp;
static void jws(void) { while (*jp == ' ' || *jp == '\t' || *jp == '\n' || *jp == '\r') jp++; }
static J *jnew(int t) { J *j = calloc(1, sizeof *j); j->type = t; return j; }
static void jfree(J *j) {
  if (!j) return;
  for (int k = 0; k < j->n; k++) { jfree(j->kids[k]); if (j->keys) free(j->keys[k]); }
  free(j->kids); free(j->keys); free(j->s); free(j);
}
static void jpush(J *p, char *key, J *c) {
  if (p->n == p->cap) {
    p->cap = p->cap ? 2 * p->cap : 8;
    p->kids = realloc(p->kids, p->cap * sizeof *p->kids);
    if (p->type == J_OBJ) p->keys = realloc(p->keys, p->cap * sizeof *p->keys);
  }
  if (p->type == J_OBJ) p->keys[p->n] = key;
  p->kids[p->n++] = c;
}
static char *jstr(void) {
  if (*jp != '"') return NULL;
  jp++;
  size_t cap = 32, n = 0; char *b = malloc(cap);
  while (*jp && *jp != '"') {
    char c = *jp++;
    if (c == '\\') {
      c = *jp++;
      switch (c) {
      case 'n': c = '\n'; break; case 't': c = '\t'; break; case 'r': c = '\r'; break;
      case 'b': c = '\b'; break; case 'f': c = '\f'; break;
      case 'u': { unsigned v = 0; for (int k = 0; k < 4 && *jp; k++) { char h = *jp++; v = v * 16 + (h <= '9' ? h - '0' : (h | 32) - 'a' + 10); } c = v < 128 ? (char)v : '?'; break; }
      default: break;
      }
    }
    if (n + 2 > cap) b = realloc(b, cap *= 2);
    b[n++] = c;
  }
  if (*jp != '"') { free(b); return NULL; }
  jp++; b[n] = 0; return b;
}
static J *jval(int depth) {
  if (depth > 64) return NULL;
  jws();
  if (*jp == '{') {
    jp++; J *o = jnew(J_OBJ); jws();
    if (*jp == '}') { jp++; return o; }
    for (;;) {
      jws(); char *k = jstr(); if (!k) { jfree(o); return NULL; }
      jws(); if (*jp != ':') { free(k); jfree(o); return NULL; } jp++;
      J *v = jval(depth + 1); if (!v) { free(k); jfree(o); return NULL; }
      jpush(o, k, v); jws();
      if (*jp == ',') { jp++; continue; }
      if (*jp == '}') { jp++; return o; }
      jfree(o); return NULL;
    }
  }
  if (*jp == '[') {
    jp++; J *a = jnew(J_ARR); jws();
    if (*jp == ']') { jp++; return a; }
    for (;;) {
      J *v = jval(depth + 1); if (!v) { jfree(a); return NULL; }
      jpush(a, NULL, v); jws();
      if (*jp == ',') { jp++; continue; }
      if (*jp == ']') { jp++; return a; }
      jfree(a); return NULL;
    }
  }
  if (*jp == '"') { char *s = jstr(); if (!s) return NULL; J *j = jnew(J_STR); j->s = s; return j; }
  if (!strncmp(jp, "true", 4)) { jp += 4; J *j = jnew(J_BOOL); j->i = 1; return j; }
  if (!strncmp(jp, "false", 5)) { jp += 5; J *j = jnew(J_BOOL); return j; }
  if (!strncmp(jp, "null", 4)) { jp += 4; return jnew(J_NULL); }
  if (*jp == '-' || (*jp >= '0' && *jp <= '9')) {
    const char *st = jp; char *e1, *e2;
    errno = 0; ll v = strtoll(st, &e1, 10); int ierr = errno;
    double d = strtod(st, &e2);
    J *j = jnew(J_NUM); j->d = d;
    if (e1 == e2 && !ierr) { j->isint = 1; j->i = v; } else { j->isint = 0; }
    jp = e2 > e1 ? e2 : e1; return j;
  }
  return NULL;
}
static J *jget(J *o, const char *k) {
  if (!o || o->type != J_OBJ) return NULL;
  for (int i = 0; i < o->n; i++) if (!strcmp(o->keys[i], k)) return o->kids[i];
  return NULL;
}

/* ---------------- output ---------------- */
static char *ob; static size_t obn, obcap;
static void oput(const char *s, size_t n) {
  if (obn + n + 1 > obcap) { while (obn + n + 1 > obcap) obcap = obcap ? 2 * obcap : 1 << 16; ob = realloc(ob, obcap); }
  memcpy(ob + obn, s, n); obn += n;
}
static void os(const char *s) { oput(s, strlen(s)); }
static void oll(ll v) { char b[32]; int n = snprintf(b, sizeof b, "%lld", v); oput(b, n); }
static void ostr(const char *s) {
  os("\"");
  for (; *s; s++) {
    unsigned char c = *s; char b[8];
    if (c == '"' || c == '\\') { b[0] = '\\'; b[1] = c; oput(b, 2); }
    else if (c < 0x20) { snprintf(b, sizeof b, "\\u%04x", c); os(b); }
    else oput((char *)&c, 1);
  }
  os("\"");
}
static void oflush(void) { os("\n"); fwrite(ob, 1, obn, stdout); fflush(stdout); obn = 0; }

/* ---------------- zones ---------------- */
static char zdir[4096];
typedef struct { char *name; timezone_t tz; int ok; int noffs; int offs[256]; } Zone;
static Zone *zones; static int nz, zcap;

static int valid_name(const char *n) {
  if (!*n || n[0] == '/' || strstr(n, "..") || strlen(n) > 255) return 0;
  for (const char *p = n; *p; p++)
    if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || strchr("/_-+", *p))) return 0;
  return 1;
}
static ll be32(const unsigned char *p) { return (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]); }

/* Read UT offsets from the TZif type tables (v1 and v2+ blocks). Returns 0 if
   the file is not TZif. */
static int tzif_offsets(const char *path, Zone *z) {
  FILE *f = fopen(path, "rb"); if (!f) return 0;
  static unsigned char buf[1 << 20];
  size_t n = fread(buf, 1, sizeof buf, f); fclose(f);
  if (n < 44 || memcmp(buf, "TZif", 4)) return 0;
  size_t pos = 0; int pass = 0;
  while (pos + 44 <= n && !memcmp(buf + pos, "TZif", 4) && pass < 2) {
    int ver = buf[pos + 4];
    ll isut = be32(buf + pos + 20), isstd = be32(buf + pos + 24), leap = be32(buf + pos + 28);
    ll timecnt = be32(buf + pos + 32), typecnt = be32(buf + pos + 36), charcnt = be32(buf + pos + 40);
    int tsz = pass == 0 ? 4 : 8;
    size_t p = pos + 44 + timecnt * tsz + timecnt;
    for (ll k = 0; k < typecnt && p + 6 <= n; k++, p += 6) {
      int o = (int)be32(buf + p), seen = 0;
      for (int q = 0; q < z->noffs; q++) if (z->offs[q] == o) seen = 1;
      if (!seen && z->noffs < 256) z->offs[z->noffs++] = o;
    }
    p += charcnt + leap * (tsz + 4) + isstd + isut;
    pos = p; pass++;
    if (ver == 0) break;
  }
  return 1;
}
static Zone *getzone(const char *name) {
  for (int i = 0; i < nz; i++) if (!strcmp(zones[i].name, name)) return &zones[i];
  if (nz == zcap) { zcap = zcap ? 2 * zcap : 64; zones = realloc(zones, zcap * sizeof *zones); }
  Zone *z = &zones[nz++]; memset(z, 0, sizeof *z); z->name = strdup(name);
  if (!valid_name(name)) return z;
  char path[8192]; snprintf(path, sizeof path, "%s/%s", zdir, name);
  if (!tzif_offsets(path, z)) return z;
  z->tz = tzalloc(path);
  z->ok = z->tz != NULL;
  return z;
}

/* ---------------- calendar ---------------- */
static ll days_from_civil(ll y, ll m, ll d) {
  y -= m <= 2;
  ll era = (y >= 0 ? y : y - 399) / 400;
  ll yoe = y - era * 400;
  ll doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  ll doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
/* off(t): returns 1 on success */
static int off_at(Zone *z, ll t, int *off, struct tm *out) {
  time_t tt = (time_t)t; struct tm tm;
  if (!localtime_rz(z->tz, &tt, &tm)) return 0;
  *off = (int)tm.tm_gmtoff; if (out) *out = tm; return 1;
}
static void add_off(Zone *z, int o) {
  for (int q = 0; q < z->noffs; q++) if (z->offs[q] == o) return;
  if (z->noffs < 256) z->offs[z->noffs++] = o;
}

static void do_u2l(J *req) {
  J *zn = jget(req, "zone"), *ts = jget(req, "t");
  if (!zn || zn->type != J_STR || !ts || ts->type != J_ARR) { os("{\"error\":\"bad request\"}"); return; }
  Zone *z = getzone(zn->s);
  os("{\"r\":[");
  for (int i = 0; i < ts->n; i++) {
    if (i) os(",");
    J *v = ts->kids[i];
    if (!z->ok) { os("\"err:unknown zone\""); continue; }
    if (v->type != J_NUM || !v->isint) { os("\"err:bad t\""); continue; }
    int o; struct tm tm;
    if (!off_at(z, v->i, &o, &tm)) { os("\"err:localtime_rz failed (overflow)\""); continue; }
    os("["); oll(o); os(",");
    if (tm.tm_zone) ostr(tm.tm_zone); else os("null");
    os(tm.tm_isdst > 0 ? ",true]" : tm.tm_isdst == 0 ? ",false]" : ",null]");
  }
  os("]}");
}

static int cmpll(const void *a, const void *b) { ll x = *(const ll *)a, y = *(const ll *)b; return x < y ? -1 : x > y; }

static void l2u_one(Zone *z, J *v) {
  if (!z->ok) { os("{\"default\":\"err:unknown zone\"}"); return; }
  if (v->type != J_ARR || v->n != 6) { os("{\"default\":\"err:bad local\"}"); return; }
  ll f[6];
  for (int k = 0; k < 6; k++) { if (v->kids[k]->type != J_NUM || !v->kids[k]->isint) { os("{\"default\":\"err:bad local\"}"); return; } f[k] = v->kids[k]->i; }
  if (f[1] < 1 || f[1] > 12 || f[2] < 1 || f[2] > 31 || f[3] < 0 || f[3] > 23 || f[4] < 0 || f[4] > 59 || f[5] < 0 || f[5] > 60
      || f[0] < -100000000LL || f[0] > 100000000LL) { os("{\"default\":\"err:field out of range\"}"); return; }
  ll W = days_from_civil(f[0], f[1], f[2]) * 86400 + f[3] * 3600 + f[4] * 60 + f[5];
  /* safety net: offsets observed around W */
  for (int k = -3; k <= 3; k++) { int o; if (off_at(z, W + k * 86400LL, &o, NULL)) add_off(z, o); }
  ll cand[256]; int nc = 0; int anyok = 0;
  int lo_off = INT_MAX, hi_off = INT_MIN;
  for (int q = 0; q < z->noffs; q++) {
    int o = z->offs[q], oo;
    if (o < lo_off) lo_off = o;
    if (o > hi_off) hi_off = o;
    if (!off_at(z, W - o, &oo, NULL)) continue;
    anyok = 1;
    if (oo == o) cand[nc++] = W - o;
  }
  if (!anyok) { os("{\"default\":\"err:out of range\",\"candidates\":[]}"); return; }
  qsort(cand, nc, sizeof *cand, cmpll);
  ll earlier, later, def; const char *kind;
  if (nc >= 1) { earlier = cand[0]; later = cand[nc - 1]; def = earlier; kind = nc == 1 ? "unique" : "overlap"; }
  else {
    /* gap: bisection for sign change of g(t) = t + off(t) - W */
    ll a = W - hi_off - 1, b = W - lo_off + 1; int oa, ob2;
    if (!off_at(z, a, &oa, NULL) || !off_at(z, b, &ob2, NULL)) { os("{\"default\":\"err:gap at range edge\",\"candidates\":[]}"); return; }
    /* invariant: g(a) < 0 < g(b) */
    while (b - a > 1) {
      ll m = a + (b - a) / 2; int om;
      if (!off_at(z, m, &om, NULL)) break;
      if (m + om - W < 0) a = m; else b = m;
    }
    int obef, oaft; off_at(z, b - 1, &obef, NULL); off_at(z, b, &oaft, NULL);
    earlier = W - oaft; later = W - obef; def = later; kind = "gap";
  }
  os("{\"default\":"); oll(def);
  os(",\"earlier\":"); oll(earlier);
  os(",\"later\":"); oll(later);
  os(",\"kind\":\""); os(kind); os("\",\"candidates\":[");
  for (int k = 0; k < nc; k++) { if (k) os(","); oll(cand[k]); }
  os("],\"mktime\":");
  struct tm tm; memset(&tm, 0, sizeof tm);
  if (f[0] - 1900 >= INT_MIN && f[0] - 1900 <= INT_MAX) {
    tm.tm_year = (int)(f[0] - 1900); tm.tm_mon = (int)f[1] - 1; tm.tm_mday = (int)f[2];
    tm.tm_hour = (int)f[3]; tm.tm_min = (int)f[4]; tm.tm_sec = (int)f[5]; tm.tm_isdst = -1;
    errno = 0; time_t r = mktime_z(z->tz, &tm);
    if (r == (time_t)-1 && errno) os("\"err:mktime_z\""); else oll((ll)r);
  } else os("null");
  os("}");
}

static void do_l2u(J *req) {
  J *zn = jget(req, "zone"), *ls = jget(req, "local");
  if (!zn || zn->type != J_STR || !ls || ls->type != J_ARR) { os("{\"error\":\"bad request\"}"); return; }
  Zone *z = getzone(zn->s);
  os("{\"r\":[");
  for (int i = 0; i < ls->n; i++) { if (i) os(","); l2u_one(z, ls->kids[i]); }
  os("]}");
}

static int cmpstr(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
#include <dirent.h>
#include <sys/stat.h>
static char **zl; static int nzl, zlcap;
static void walk(const char *rel) {
  char path[8192]; snprintf(path, sizeof path, "%s%s%s", zdir, *rel ? "/" : "", rel);
  DIR *d = opendir(path); if (!d) return;
  struct dirent *e;
  while ((e = readdir(d))) {
    if (e->d_name[0] == '.') continue;
    char r2[4096], p2[8192]; snprintf(r2, sizeof r2, "%s%s%s", rel, *rel ? "/" : "", e->d_name);
    snprintf(p2, sizeof p2, "%s/%s", zdir, r2);
    struct stat st; if (stat(p2, &st)) continue;
    if (S_ISDIR(st.st_mode)) { walk(r2); continue; }
    if (!strcmp(r2, "posixrules") || !strcmp(r2, "localtime")) continue;
    FILE *f = fopen(p2, "rb"); if (!f) continue;
    char m[4]; size_t n = fread(m, 1, 4, f); fclose(f);
    if (n == 4 && !memcmp(m, "TZif", 4)) {
      if (nzl == zlcap) { zlcap = zlcap ? 2 * zlcap : 512; zl = realloc(zl, zlcap * sizeof *zl); }
      zl[nzl++] = strdup(r2);
    }
  }
  closedir(d);
}

int main(int argc, char **argv) {
  snprintf(zdir, sizeof zdir, "%s", argc > 1 ? argv[1] : TZDIR);
  char vpath[8192], tzver[64] = "";
  snprintf(vpath, sizeof vpath, "%s/version", zdir);
  FILE *vf = fopen(vpath, "r");
  if (vf) { if (fgets(tzver, sizeof tzver, vf)) tzver[strcspn(tzver, "\r\n")] = 0; fclose(vf); }
  size_t cap = 1 << 16; char *line = malloc(cap);
  for (;;) {
    size_t n = 0; int c;
    while ((c = getchar()) != EOF && c != '\n') { if (n + 2 > cap) line = realloc(line, cap *= 2); line[n++] = (char)c; }
    if (c == EOF && n == 0) break;
    line[n] = 0;
    jp = line; jws(); if (!*jp) { if (c == EOF) break; continue; }
    J *req = jval(0);
    J *op = jget(req, "op");
    if (!req || !op || op->type != J_STR) os("{\"error\":\"bad json\"}");
    else if (!strcmp(op->s, "version")) {
      os("{\"tzdata\":"); if (*tzver) ostr(tzver); else os("null");
      os(",\"impl\":"); char b[128]; snprintf(b, sizeof b, "tzcode-%s localtime.c (reference oracle)", *tzver ? tzver : "unknown"); ostr(b); os("}");
    } else if (!strcmp(op->s, "zones")) {
      if (!zl) { walk(""); qsort(zl, nzl, sizeof *zl, cmpstr); }
      os("{\"zones\":["); for (int i = 0; i < nzl; i++) { if (i) os(","); ostr(zl[i]); } os("]}");
    } else if (!strcmp(op->s, "u2l")) do_u2l(req);
    else if (!strcmp(op->s, "l2u")) do_l2u(req);
    else os("{\"error\":\"unknown op\"}");
    oflush();
    jfree(req);
    if (c == EOF) break;
  }
  return 0;
}
