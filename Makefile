HAJIMU ?= ../../../jp/nihongo
CXXFLAGS ?= -O2 -Wall -Wextra -std=c++17
TARGET := hajimu_html.hjp
PYTHON ?= python3
PKG_CONFIG ?= pkg-config
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
LDLIBS += -lxml2
XML_INCLUDE ?= $(shell xcrun --show-sdk-path)/usr/include/libxml2
DEP_CFLAGS := -isystem "$(XML_INCLUDE)"
else
DEP_CFLAGS := $(shell $(PKG_CONFIG) --cflags libxml-2.0)
LDLIBS += $(shell $(PKG_CONFIG) --libs libxml-2.0)
endif
ifeq ($(filter MSYS% MINGW% UCRT%,$(UNAME_S)),)
PICFLAGS := -fPIC
endif
.PHONY: all test
all: $(TARGET)
$(TARGET): plugin.cpp $(wildcard *.hpp *.h) Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -I. $(DEP_CFLAGS) $(PICFLAGS) -shared $(LDFLAGS) plugin.cpp $(LDLIBS) -o $@
test: all
	$(PYTHON) tests/regression.py "$(HAJIMU)"

.PHONY: test-strict-report
test-strict-report: all
	$(PYTHON) tests/strict_report.py "$(HAJIMU)" $(if $(and $(HAJIMU_BROWSER),$(CHROMEDRIVER)),"$(HAJIMU_BROWSER)" "$(CHROMEDRIVER)")
