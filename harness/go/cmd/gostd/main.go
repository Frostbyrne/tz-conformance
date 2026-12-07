// gostd: Go standard library time zone loading from TZif files on disk.
// Does NOT import time/tzdata, so there is no embedded fallback.
//
// argv[1] selects the implementation:
//
//	file  (impl "go-stdlib")          If TZ_CONFORMANCE_ZONEINFO is set, read
//	      <dir>/<zone> and call time.LoadLocationFromTZData (no fallback to the
//	      system directory). Otherwise time.LoadLocation (system dirs).
//	env   (impl "go-stdlib-ZONEINFO") Export ZONEINFO=$TZ_CONFORMANCE_ZONEINFO
//	      and call time.LoadLocation. NB: Go silently falls back to
//	      /usr/share/zoneinfo etc. for zones missing from $ZONEINFO.
package main

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
	"time"

	"tzconformance/harness/go/common"
)

func validName(name string) error {
	if name == "" || strings.Contains(name, "..") || name[0] == '/' || name[0] == '\\' {
		return errors.New("invalid zone name")
	}
	return nil
}

func main() {
	mode := "file"
	if len(os.Args) > 1 {
		mode = os.Args[1]
	}
	custom := os.Getenv("TZ_CONFORMANCE_ZONEINFO")
	dataDir := "/usr/share/zoneinfo"
	if custom != "" {
		dataDir = custom
	}
	l := common.Loader{Tzdata: func() any { return common.DirVersion(dataDir) }}
	switch mode {
	case "file":
		l.Impl = "go-stdlib time.LoadLocation"
		l.Load = time.LoadLocation
		if custom != "" {
			l.Impl = "go-stdlib time.LoadLocationFromTZData(<TZ_CONFORMANCE_ZONEINFO>/zone)"
			l.Load = func(name string) (*time.Location, error) {
				if err := validName(name); err != nil {
					return nil, err
				}
				b, err := os.ReadFile(filepath.Join(custom, filepath.FromSlash(name)))
				if err != nil {
					return nil, err
				}
				return time.LoadLocationFromTZData(name, b)
			}
		}
	case "env":
		l.Impl = "go-stdlib time.LoadLocation with ZONEINFO"
		if custom != "" {
			os.Setenv("ZONEINFO", custom)
		}
		l.Load = time.LoadLocation
	default:
		fmt.Fprintln(os.Stderr, "usage: gostd file|env")
		os.Exit(2)
	}
	l.Zones = func() ([]string, error) {
		return common.DirZones(dataDir, func(z string) error { _, err := l.Load(z); return err })
	}
	common.Run(l)
}
