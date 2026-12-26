package main

import (
	"net/http/httptest"
	"testing"
)

// The number in /api/screen?n= becomes part of a command sent to the car.
func TestExtraCmd(t *testing.T) {
	for url, want := range map[string]string{
		"/api/boot":               "BOOT",
		"/api/boot/preview":       "BOOT",
		"/api/screen?n=0":         "SCREEN 0",
		"/api/screen/preview?n=6": "SCREEN 6",
		"/api/screen?n=7":         "",
		"/api/screen?n=-1":        "",
		"/api/screen?n=1%20DEL":   "",
		"/api/screen":             "",
	} {
		got, err := extraCmd(httptest.NewRequest("GET", url, nil))
		if got != want || (err == nil) != (want != "") {
			t.Errorf("%s: got %q, %v; want %q", url, got, err, want)
		}
	}
}
