# emocar server — day-to-day targets. `make` alone lists them.
#
# Typical session (plug the car in over USB first):
#   make run          # build + start the UI on http://localhost:8080
#   make status       # is the car there, which slots are loaded
#   make assign STATE=2 GIF=hoamat.gif

LISTEN    ?= :8080
UI        ?= http://localhost:8080
PORT      ?=                       # empty = let the server auto-detect the car

JSON      := python3 -m json.tool

.PHONY: help build run down open vet test wasm web app clean status assign dist

help:
	@echo "build      compile ./emocar-server"
	@echo "run        build + serve the UI on $(UI)"
	@echo "down       stop a running emocar-server"
	@echo "open       open the UI in the browser"
	@echo "status     ask the car what it is playing (needs the server running)"
	@echo "assign     push one GIF: make assign STATE=2 GIF=hoamat.gif [PROFILE=sh1106_128x64] [THRESHOLD=128] [INVERT=1] [SCALE=fit] [DITHER=none]"
	@echo "           (needs the server running)"
	@echo "vet        go vet"
	@echo "test       go test (the wasm comparison needs node, else it is skipped)"
	@echo "wasm       build qgif.wasm + wasm_exec.js for the web app into $(WASM_OUT)/"
	@echo "web        wasm + i18n.js: everything the WiFi web app in $(WASM_OUT)/ needs"
	@echo "           (make run serves it at /app/; open http://<car>/?app=http://<this PC>:8080/app/)"
	@echo "app        the whole web app in one folder, as Pages serves it: make app OUT=dir"
	@echo "clean      remove the binary and dist/"
	@echo "dist       cross-compile release archives into dist/ [VERSION=v0.1.0]"

build:
	go build -o emocar-server .

# The server owns the serial port while it runs, so `make down` before reflashing.
# The binary's default library is gifs/ next to it (the layout a user unzips); in the repo
# the dev libraries live one level up, so name them. ../gifs is deliberately NOT in the
# list: it holds renamed copies of emoji_lib files (mkanim placeholder sources), which put
# the same animation in the library under two names and made assignments look duplicated.
DEV_LIB     ?= ../emoji_lib,../downloads/00_Main
DEV_UPLOADS ?= ../downloads/uploads
run: build
	./emocar-server -listen $(LISTEN) $(if $(PORT),-port $(PORT),) -lib $(DEV_LIB) -uploads $(DEV_UPLOADS) -app $(WASM_OUT)

down:
	@pkill -x emocar-server && echo "emocar-server stopped" || echo "emocar-server not running"

open:
	xdg-open $(UI)

vet:
	go vet ./...

test:
	go test ./...

# The browser's GIF -> .qgif converter. wasm_exec.js must come from the same Go release
# as the .wasm, so both are build outputs, never committed.
WASM_OUT ?= ../web
wasm:
	mkdir -p $(WASM_OUT)
	GOOS=js GOARCH=wasm go build -trimpath -ldflags '-s -w' -o $(WASM_OUT)/qgif.wasm ./cmd/qgif-wasm
	cp "$$(go env GOROOT)/lib/wasm/wasm_exec.js" $(WASM_OUT)/
	@ls -l $(WASM_OUT)/qgif.wasm $(WASM_OUT)/wasm_exec.js

# The app shares the EN | VI strings with the server pages: i18n.js = the strings, then
# the code that reads them, the same file the Go server serves at /i18n.js.
web: wasm
	{ printf 'const I18N = { en: '; cat web/i18n/eng.json; printf ', vi: '; \
	  cat web/i18n/vie.json; printf ' };\n'; cat web/i18n.js; } > $(WASM_OUT)/i18n.js

# One folder with everything the starter page loads — what CI deploys to app/<tag>/,
# and, with index.html + page.js added, the Page at the site root.
app:
	@test -n "$(OUT)" || { echo "usage: make app OUT=dir"; exit 1; }
	$(MAKE) web WASM_OUT=$(abspath $(OUT))
	cp ../web/app.js ../web/app.css $(OUT)/

clean:
	rm -f emocar-server
	rm -rf dist

# ---------------- release packaging ----------------

VERSION   ?= dev
# os/arch pairs; windows binaries get .exe, unix archives are .tar.gz, windows .zip
PLATFORMS := linux/amd64 linux/arm64 darwin/amd64 darwin/arm64 windows/amd64

dist:
	rm -rf dist && mkdir -p dist
	@set -e; for p in $(PLATFORMS); do \
	  os=$${p%/*}; arch=$${p#*/}; ext=; [ "$$os" = windows ] && ext=.exe; \
	  name=emocar-server_$(VERSION)_$${os}_$${arch}; \
	  echo "  $$os/$$arch"; \
	  mkdir -p dist/$$name; \
	  CGO_ENABLED=0 GOOS=$$os GOARCH=$$arch go build -trimpath -ldflags '-s -w' \
	    -o dist/$$name/emocar-server$$ext .; \
	  cp README.md dist/$$name/; \
	  if [ "$$os" = windows ]; then (cd dist && zip -qr $$name.zip $$name); \
	  else tar -czf dist/$$name.tar.gz -C dist $$name; fi; \
	  rm -rf dist/$$name; \
	done
	cd dist && sha256sum * > SHA256SUMS
	@ls -lh dist

# ---------------- talking to the car ----------------

status:
	@curl -sS -m 10 $(UI)/api/car/status | $(JSON)

# STATE=0..2 (NORMAL FAST SPINNING), GIF=<library name>; knobs optional.
# PROFILE defaults to the first entry in profiles.json when empty.
PROFILE   ?=
THRESHOLD ?= 128
SCALE     ?= fit
DITHER    ?= none
assign:
	@test -n "$(STATE)" -a -n "$(GIF)" || { echo "usage: make assign STATE=0..2 GIF=name.gif"; exit 1; }
	@curl -sS -m 30 -X POST $(UI)/api/assign -H 'Content-Type: application/json' \
	  -d '{"state":$(STATE),"name":"$(GIF)","profile":"$(PROFILE)","threshold":$(THRESHOLD),"invert":$(if $(INVERT),true,false),"scale":"$(SCALE)","dither":"$(DITHER)"}' | $(JSON)
