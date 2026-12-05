package main

import (
	"encoding/json"
	"os"
	"regexp"
	"sort"
	"strings"
	"testing"
)

// The pages that use i18n.js: the server's three, the WiFi web app, and the github.io Page.
func i18nPages(t *testing.T) map[string]string {
	pages := map[string]string{
		"web/index.html":     string(indexHTML),
		"web/configs.html":   string(configsHTML),
		"web/dashboard.html": string(dashboardHTML),
	}
	for _, name := range []string{"../web/app.js", "../web/index.html", "../web/page.js"} {
		b, err := os.ReadFile(name)
		if err != nil {
			t.Fatal(err)
		}
		pages[name] = string(b)
	}
	return pages
}

func i18nLang(t *testing.T, name string, data []byte) map[string]string {
	var m map[string]string
	if err := json.Unmarshal(data, &m); err != nil {
		t.Fatalf("%s: %v", name, err)
	}
	return m
}

var placeholderRE = regexp.MustCompile(`\{\w+\}`)

func placeholders(s string) string {
	p := placeholderRE.FindAllString(s, -1)
	sort.Strings(p)
	return strings.Join(p, " ")
}

// eng.json and vie.json carry the same keys, and each pair the same {placeholders}.
func TestI18nLanguagesMatch(t *testing.T) {
	en := i18nLang(t, "eng.json", i18nEng)
	vi := i18nLang(t, "vie.json", i18nVie)
	for k, v := range en {
		w, ok := vi[k]
		switch {
		case !ok:
			t.Errorf("vie.json has no %q", k)
		case v == "" || w == "":
			t.Errorf("%q is empty", k)
		case placeholders(v) != placeholders(w):
			t.Errorf("%q: eng has {%s}, vie has {%s}", k, placeholders(v), placeholders(w))
		}
	}
	for k := range vi {
		if _, ok := en[k]; !ok {
			t.Errorf("eng.json has no %q", k)
		}
	}
}

var (
	keyUseRE    = regexp.MustCompile(`data-i18n(?:-title)?="([^"]+)"|\btr\('([^']+)'|'((?:anim|configs|dash|page|set)\.[\w.]+)'`)
	fieldRE     = regexp.MustCompile(`\['([A-Z_]+)', '`)
	dataTipRE   = regexp.MustCompile(`data-tip="([A-Z_]+)"`)
	derivedKeys = regexp.MustCompile(`^configs\.(label|tip)\.`)
)

// Every key a page names is in eng.json, and every key in eng.json is used by a page.
// configs.html builds two kinds of key from a config.h name: configs.label.<name> for each
// FIELDS row, configs.tip.<name> for each FIELDS row and data-tip chip.
func TestI18nKeysUsed(t *testing.T) {
	en := i18nLang(t, "eng.json", i18nEng)
	used := map[string]bool{}
	all := ""
	for name, src := range i18nPages(t) {
		all += src
		for _, m := range keyUseRE.FindAllStringSubmatch(src, -1) {
			k := m[1] + m[2] + m[3]
			if strings.HasSuffix(k, ".") { // a prefix: tr('configs.tip.' + k)
				continue
			}
			used[k] = true
			if _, ok := en[k]; !ok {
				t.Errorf("%s uses %q, not in eng.json", name, k)
			}
		}
	}
	cfg := string(configsHTML)
	for _, m := range fieldRE.FindAllStringSubmatch(cfg, -1) {
		used["configs.label."+m[1]], used["configs.tip."+m[1]] = true, true
	}
	for _, m := range dataTipRE.FindAllStringSubmatch(cfg, -1) {
		used["configs.tip."+m[1]] = true
	}
	for k := range en {
		if derivedKeys.MatchString(k) {
			if !used[k] {
				t.Errorf("eng.json %q: no FIELDS row or data-tip in configs.html", k)
			}
			continue
		}
		if !used[k] && !strings.Contains(all, "'"+k+"'") {
			t.Errorf("eng.json %q is used by no page", k)
		}
	}
	for k := range used {
		if derivedKeys.MatchString(k) {
			if _, ok := en[k]; !ok {
				t.Errorf("configs.html needs %q, not in eng.json", k)
			}
		}
	}
}
