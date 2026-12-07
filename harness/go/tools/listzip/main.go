// listzip prints the file names in a zip archive (used to list the zones in
// $GOROOT/lib/time/zoneinfo.zip, the source of time/tzdata's embedded copy).
package main

import (
	"archive/zip"
	"fmt"
	"os"
)

func main() {
	r, err := zip.OpenReader(os.Args[1])
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	for _, f := range r.File {
		if !f.FileInfo().IsDir() {
			fmt.Println(f.Name)
		}
	}
}
