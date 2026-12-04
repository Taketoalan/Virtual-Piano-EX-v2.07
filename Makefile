CC ?= cc
PKG_CONFIG ?= pkg-config

VERSION := 2.07
TARGET  := virtual-piano-ex
PREFIX  ?= /usr/local
BINDIR  ?= $(PREFIX)/bin
APPDIR  ?= $(PREFIX)/share/applications
ICONDIR ?= $(PREFIX)/share/icons/hicolor/scalable/apps

GTK_CFLAGS := $(shell $(PKG_CONFIG) --cflags gtk+-3.0 alsa)
GTK_LIBS   := $(shell $(PKG_CONFIG) --libs gtk+-3.0 alsa)

CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wno-deprecated-declarations \
           -pthread $(GTK_CFLAGS)
LDLIBS  := $(GTK_LIBS) -lm -pthread

SRC     := src/main.c src/piano.c src/keymap.c src/audio.c
BUILD   := build
OBJ     := $(patsubst src/%.c,$(BUILD)/%.o,$(SRC))
DEP     := $(OBJ:.o=.d)

.PHONY: all clean run install uninstall

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) $(LDLIBS) -o $@

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET)

install: $(TARGET)
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)/$(TARGET)
	install -d $(DESTDIR)$(APPDIR)
	install -m 644 data/$(TARGET).desktop $(DESTDIR)$(APPDIR)/$(TARGET).desktop
	install -d $(DESTDIR)$(ICONDIR)
	install -m 644 data/$(TARGET).svg $(DESTDIR)$(ICONDIR)/$(TARGET).svg
	@echo "Instalado en $(DESTDIR)$(BINDIR)/$(TARGET)"

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(TARGET)
	rm -f $(DESTDIR)$(APPDIR)/$(TARGET).desktop
	rm -f $(DESTDIR)$(ICONDIR)/$(TARGET).svg

clean:
	rm -rf $(BUILD) $(TARGET)

-include $(DEP)
