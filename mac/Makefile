APP     := dist/gogobypass.app
BIN     := $(APP)/Contents/MacOS/gogobypass
SRC     := src/main.m src/log.m src/machine.m src/license.m src/mru.m src/switcher.m src/tap.m src/gate.m
HDR     := src/gb.h
CFLAGS  := -x objective-c++ -std=c++17 -fobjc-arc -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=11.0 \
           -DGB_BUILD_DATE=\"$(shell date +%Y-%m-%d)\"
LDFLAGS := -framework Cocoa -framework ApplicationServices -framework Security \
           -framework IOKit -framework DiskArbitration -framework CoreServices
PUB     := ../win/src/license_pub.inc

all: $(BIN)

$(BIN): $(SRC) $(HDR) $(PUB) Info.plist
	@mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Resources
	cp Info.plist $(APP)/Contents/Info.plist
	clang $(CFLAGS) -I../win/src -o $(BIN) $(SRC) $(LDFLAGS)
	codesign --force --sign - $(APP) 2>/dev/null || true
	@echo "built $(APP)"

install: all
	@mkdir -p "$(HOME)/Applications"
	rm -rf "$(HOME)/Applications/gogobypass.app"
	cp -R $(APP) "$(HOME)/Applications/"
	@echo "installed to $(HOME)/Applications/gogobypass.app"

clean:
	rm -rf dist

.PHONY: all install clean
