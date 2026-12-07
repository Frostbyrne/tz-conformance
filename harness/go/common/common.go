// Package common implements the tz-conformance line protocol on top of the Go
// standard library "time" package. Each binary supplies a Loader.
package common

import (
	"bufio"
	"encoding/json"
	"fmt"
	"io"
	"os"
	"runtime"
	"sort"
	"strconv"
	"time"
)

// Loader abstracts how a *time.Location is obtained.
type Loader struct {
	Impl   string     // impl name reported by op=version
	Tzdata func() any // string or nil
	Load   func(name string) (*time.Location, error)
	Zones  func() ([]string, error)
}

type request struct {
	Op    string            `json:"op"`
	Zone  string            `json:"zone"`
	T     []json.RawMessage `json:"t"`
	Local []json.RawMessage `json:"local"`
}

func errStr(format string, a ...any) string { return "err:" + fmt.Sprintf(format, a...) }

// Run serves requests on stdin until EOF.
func Run(l Loader) {
	in := bufio.NewReaderSize(os.Stdin, 1<<20)
	out := bufio.NewWriterSize(os.Stdout, 1<<20)
	cache := map[string]*time.Location{}
	for {
		line, err := in.ReadBytes('\n')
		if len(line) > 0 && !(len(line) == 1 && line[0] == '\n') {
			resp := handle(l, cache, line)
			b, merr := json.Marshal(resp)
			if merr != nil {
				b, _ = json.Marshal(map[string]any{"error": "err:marshal: " + merr.Error()})
			}
			out.Write(b)
			out.WriteByte('\n')
			out.Flush()
		}
		if err == io.EOF {
			return
		}
		if err != nil {
			fmt.Fprintln(os.Stderr, "read error:", err)
			return
		}
	}
}

func handle(l Loader, cache map[string]*time.Location, line []byte) (resp any) {
	defer func() {
		if r := recover(); r != nil {
			resp = map[string]any{"error": errStr("panic: %v", r)}
		}
	}()
	var req request
	if err := json.Unmarshal(line, &req); err != nil {
		return map[string]any{"error": errStr("bad json: %v", err)}
	}
	switch req.Op {
	case "version":
		return map[string]any{"tzdata": l.Tzdata(), "impl": l.Impl + " (" + runtime.Version() + ")"}
	case "zones":
		zs, err := l.Zones()
		if err != nil {
			return map[string]any{"error": errStr("%v", err), "zones": []string{}}
		}
		sort.Strings(zs)
		return map[string]any{"zones": zs}
	case "u2l", "l2u":
		loc, ok := cache[req.Zone]
		var lerr error
		if !ok {
			loc, lerr = l.Load(req.Zone)
			if lerr == nil {
				cache[req.Zone] = loc
			}
		}
		if req.Op == "u2l" {
			r := make([]any, len(req.T))
			for i, n := range req.T {
				if lerr != nil {
					r[i] = errStr("load: %v", lerr)
					continue
				}
				r[i] = u2l(loc, n)
			}
			return map[string]any{"r": r}
		}
		r := make([]any, len(req.Local))
		for i, f := range req.Local {
			if lerr != nil {
				r[i] = map[string]any{"default": errStr("load: %v", lerr)}
				continue
			}
			r[i] = map[string]any{"default": l2u(loc, f)}
		}
		return map[string]any{"r": r}
	default:
		return map[string]any{"error": errStr("unknown op %q", req.Op)}
	}
}

func u2l(loc *time.Location, raw json.RawMessage) (res any) {
	defer func() {
		if r := recover(); r != nil {
			res = errStr("panic: %v", r)
		}
	}()
	t, err := strconv.ParseInt(string(raw), 10, 64)
	if err != nil {
		return errStr("bad t %s: %v", raw, err)
	}
	tm := time.Unix(t, 0).In(loc)
	abbr, off := tm.Zone()
	return []any{off, abbr, tm.IsDST()}
}

// l2u: time.Date semantics. Go's documentation: "In such cases [gap or
// overlap], the choice of time zone, and therefore the time, is not
// guaranteed." Go offers no earlier/later disambiguation, so those keys are
// omitted.
func l2u(loc *time.Location, raw json.RawMessage) (res any) {
	defer func() {
		if r := recover(); r != nil {
			res = errStr("panic: %v", r)
		}
	}()
	var f []json.RawMessage
	if err := json.Unmarshal(raw, &f); err != nil {
		return errStr("bad local %s: %v", raw, err)
	}
	if len(f) != 6 {
		return errStr("need 6 fields, got %d", len(f))
	}
	var v [6]int
	for i, n := range f {
		x, err := strconv.ParseInt(string(n), 10, 0)
		if err != nil {
			return errStr("bad field %d %s: %v", i, n, err)
		}
		v[i] = int(x)
	}
	return time.Date(v[0], time.Month(v[1]), v[2], v[3], v[4], v[5], 0, loc).Unix()
}
