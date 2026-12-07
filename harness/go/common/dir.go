package common

import (
	"bufio"
	"bytes"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
)

// DirVersion reads "# version X" from <dir>/tzdata.zi, else <dir>/version or <dir>/+VERSION.
func DirVersion(dir string) any {
	if f, err := os.Open(filepath.Join(dir, "tzdata.zi")); err == nil {
		defer f.Close()
		s := bufio.NewScanner(f)
		if s.Scan() {
			if v, ok := strings.CutPrefix(s.Text(), "# version "); ok {
				return strings.TrimSpace(v)
			}
		}
	}
	for _, f := range []string{"version", "+VERSION"} {
		if b, err := os.ReadFile(filepath.Join(dir, f)); err == nil {
			if v := strings.TrimSpace(string(b)); v != "" {
				return v
			}
		}
	}
	return nil
}

// DirZones lists every TZif file under dir (skipping posix/, right/,
// localtime, posixrules), keeping only those load() accepts.
func DirZones(dir string, load func(string) error) ([]string, error) {
	var zs []string
	err := filepath.WalkDir(dir, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			return nil
		}
		rel, _ := filepath.Rel(dir, p)
		rel = filepath.ToSlash(rel)
		if d.IsDir() {
			if rel == "posix" || rel == "right" {
				return filepath.SkipDir
			}
			return nil
		}
		if rel == "localtime" || rel == "posixrules" {
			return nil
		}
		f, err := os.Open(p)
		if err != nil {
			return nil
		}
		var magic [4]byte
		n, _ := f.Read(magic[:])
		f.Close()
		if n != 4 || !bytes.Equal(magic[:], []byte("TZif")) {
			return nil
		}
		if load(rel) == nil {
			zs = append(zs, rel)
		}
		return nil
	})
	return zs, err
}
