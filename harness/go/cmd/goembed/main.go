// goembed: Go embedded time/tzdata database (impl "go-tzdata-embedded").
//
// time.LoadLocation only consults the embedded copy after the system
// directories fail, so to exercise the embedded data deterministically we pull
// time.loadFromEmbeddedTZData (the hook time/tzdata registers) via linkname and
// feed its bytes to time.LoadLocationFromTZData -- exactly what LoadLocation
// does internally on the embedded path. Requires -ldflags=-checklinkname=0.
// TZ_CONFORMANCE_ZONEINFO is ignored: the data is bundled.
package main

import (
	_ "embed"
	"errors"
	"strings"
	"time"
	_ "time/tzdata"
	_ "unsafe"

	"tzconformance/harness/go/common"
)

//go:linkname loadFromEmbeddedTZData time.loadFromEmbeddedTZData
var loadFromEmbeddedTZData func(zipname string) (string, error)

// Set at build time from $GOROOT/lib/time/update.bash (DATA=...), from which
// time/tzdata's zzipdata.go is generated.
var tzdataVersion = ""

//go:embed zones.txt
var zonesTxt string

func load(name string) (*time.Location, error) {
	if name == "" || strings.Contains(name, "..") || name[0] == '/' {
		return nil, errors.New("invalid zone name")
	}
	if loadFromEmbeddedTZData == nil {
		return nil, errors.New("time/tzdata not registered")
	}
	s, err := loadFromEmbeddedTZData(name)
	if err != nil {
		return nil, err
	}
	return time.LoadLocationFromTZData(name, []byte(s))
}

func main() {
	common.Run(common.Loader{
		Impl: "go-tzdata-embedded (time/tzdata)",
		Tzdata: func() any {
			if tzdataVersion == "" {
				return nil
			}
			return tzdataVersion
		},
		Load: load,
		Zones: func() ([]string, error) {
			var zs []string
			for _, z := range strings.Fields(zonesTxt) {
				if _, err := load(z); err == nil {
					zs = append(zs, z)
				}
			}
			return zs, nil
		},
	})
}
