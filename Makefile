ifneq ($(filter 0.% 1.% 2.% 3.%,$(MAKE_VERSION)),)
$(error GNU make 4.0 or newer required)
endif

# A clean goal must finish before another requested goal is evaluated, not just
# before its recipe starts: make may otherwise cache the old artifact timestamps.
ifneq ($(and $(filter clean clean-objects clean-all,$(MAKECMDGOALS)),$(word 2,$(MAKECMDGOALS))),)
.NOTPARALLEL:
.PHONY: $(MAKECMDGOALS)
$(MAKECMDGOALS):
	+$(MAKE) -f "$(firstword $(MAKEFILE_LIST))" $@
else

ifeq ($(OS),Windows_NT)
ifeq ($(origin SHELL),default)
SHELL := cmd.exe
endif
ifeq ($(origin CC),default)
CC := gcc
endif
ifeq ($(origin CXX),default)
CXX := g++
endif
endif

OS       ?= $(shell uname -s)
CC       ?= cc
CXX      ?= c++
RM       ?= rm -f
CP       ?= cp -a
MKDIR    ?= mkdir
RMDIR    ?= rmdir
WINDRES  ?= windres
# Solaris/Illumos flavors
# ginstall from coreutils
ifeq ($(OS),SunOS)
INSTALL  ?= ginstall
endif
INSTALL  ?= install
CFLAGS   ?= -Wall -g -O2
CXXFLAGS ?= -Wall -g -O2
LDFLAGS  ?= -Wall -g -O2
ifeq "$(LIBSASS_GPO)" "generate"
  override CFLAGS   += -fprofile-generate
  override CXXFLAGS += -fprofile-generate
  override LDFLAGS  += -fprofile-generate
endif
ifeq "$(LIBSASS_GPO)" "use"
  override CFLAGS   += -fprofile-use
  override CXXFLAGS += -fprofile-use
  override LDFLAGS  += -fprofile-use
endif
CMD_SHELL := $(filter cmd cmd.exe CMD.EXE,$(notdir $(subst \,/,$(SHELL))))
ifneq ($(CMD_SHELL),)
ifeq ($(origin .SHELLFLAGS),default)
.SHELLFLAGS := /c
endif
endif
CAT ?= $(if $(CMD_SHELL),type,cat)

ifneq (,$(findstring /cygdrive/,$(PATH)))
	UNAME := Cygwin
else
ifneq (,$(findstring Windows_NT,$(OS)))
	UNAME := Windows
else
ifneq (,$(findstring mingw32,$(MAKE)))
	UNAME := Windows
else
ifneq (,$(findstring MINGW32,$(shell uname -s)))
	UNAME := Windows
else
	UNAME := $(shell uname -s)
endif
endif
endif
endif

ifndef LIBSASS_VERSION
	ifneq ($(wildcard ./.git/ ),)
		LIBSASS_VERSION ?= $(shell git describe --abbrev=4 --dirty --always --tags)
	endif
	ifneq ($(wildcard VERSION),)
		LIBSASS_VERSION ?= $(shell $(CAT) VERSION)
	endif
endif
ifdef LIBSASS_VERSION
	override CFLAGS   += -DLIBSASS_VERSION="\"$(LIBSASS_VERSION)\""
	override CXXFLAGS += -DLIBSASS_VERSION="\"$(LIBSASS_VERSION)\""
endif

LIBSASS_CPPSTD ?= c++11
override CXXFLAGS += -std=$(LIBSASS_CPPSTD)
override LDFLAGS  += -std=$(LIBSASS_CPPSTD)

ifeq (Windows,$(UNAME))
	ifneq ($(BUILD),shared)
		STATIC_ALL     ?= 1
	endif
	STATIC_LIBGCC    ?= 1
	STATIC_LIBSTDCPP ?= 1
else
	STATIC_ALL       ?= 0
	STATIC_LIBGCC    ?= 0
	STATIC_LIBSTDCPP ?= 0
	MKDIR += -p
endif

ifndef SASS_LIBSASS_PATH
	SASS_LIBSASS_PATH = $(CURDIR)
endif
ifdef SASS_LIBSASS_PATH
	override CFLAGS   += -I $(SASS_LIBSASS_PATH)/include
	override CXXFLAGS += -I $(SASS_LIBSASS_PATH)/include
else
	# this is needed for mingw
	override CFLAGS   += -I include
	override CXXFLAGS += -I include
endif

override CFLAGS   += -I $(SASS_LIBSASS_PATH)/src
override CXXFLAGS += -I $(SASS_LIBSASS_PATH)/src

override CFLAGS   += $(EXTRA_CFLAGS)
override CXXFLAGS += $(EXTRA_CXXFLAGS)
override LDFLAGS  += $(EXTRA_LDFLAGS)

LDLIBS = -lm
ifneq ($(BUILD),shared)
	ifneq ($(STATIC_LIBSTDCPP),1)
		ifeq ($(UNAME),Darwin)
			LDLIBS += -lc++
		else
			LDLIBS += -lstdc++
		endif
	endif
endif

# link statically into lib
# makes it a lot more portable
# increases size by about 50KB
ifeq ($(STATIC_ALL),1)
	override LDFLAGS += -static
endif
ifeq ($(STATIC_LIBGCC),1)
	override LDFLAGS += -static-libgcc
endif
ifeq ($(STATIC_LIBSTDCPP),1)
	override LDFLAGS += -static-libstdc++
endif

ifeq ($(UNAME),Darwin)
	override CFLAGS += -stdlib=libc++
	override CXXFLAGS += -stdlib=libc++
	override LDFLAGS += -stdlib=libc++
endif

ifneq (Windows,$(UNAME))
	ifneq (FreeBSD,$(UNAME))
		ifneq (OpenBSD,$(UNAME))
			override LDFLAGS += -ldl
			LDLIBS += -ldl
		endif
	endif
endif

ifneq ($(BUILD),shared)
	BUILD := static
endif
ifeq ($(DEBUG),1)
	BUILD := debug-$(BUILD)
endif

ifndef TRAVIS_BUILD_DIR
	ifeq ($(OS),SunOS)
		PREFIX ?= /opt/local
	else
		PREFIX ?= /usr/local
	endif
else
	PREFIX ?= $(TRAVIS_BUILD_DIR)
endif

SASS_SASSC_PATH ?= sassc
SASS_SPEC_PATH ?= sass-spec
SASS_SPEC_SPEC_DIR ?= spec
LIBSASS_SPEC_SPEC_DIR ?= suites
SASSC_BIN = $(SASS_SASSC_PATH)/bin/sassc
RUBY_BIN = ruby

RESOURCES =
STATICLIB = lib/libsass.a
SHAREDLIB = lib/libsass.so
LIB_STATIC = $(SASS_LIBSASS_PATH)/lib/libsass.a
LIB_SHARED = $(SASS_LIBSASS_PATH)/lib/libsass.so
ifeq ($(UNAME),Darwin)
	SHAREDLIB = lib/libsass.dylib
	LIB_SHARED = $(SASS_LIBSASS_PATH)/lib/libsass.dylib
endif
ifeq (Windows,$(UNAME))
	SASSC_BIN = $(SASS_SASSC_PATH)/bin/sassc.exe
	RESOURCES += res/resource.rc
	SHAREDLIB  = lib/libsass.dll
	ifeq (shared,$(BUILD))
		override CFLAGS    += -D ADD_EXPORTS
		override CXXFLAGS  += -D ADD_EXPORTS
		LIB_SHARED  = $(SASS_LIBSASS_PATH)/lib/libsass.dll
	endif
else
ifneq (Cygwin,$(UNAME))
	override CFLAGS   += -fPIC
	override CXXFLAGS += -fPIC
	override LDFLAGS  += -fPIC
endif
endif

SASSC_BIN_PATH = $(realpath $(SASSC_BIN))

include Makefile.conf
OBJECTS = $(addprefix src/,$(SOURCES:.cpp=.o))
COBJECTS = $(addprefix src/,$(CSOURCES:.c=.o))
DEPFILES = $(OBJECTS:.o=.d) $(COBJECTS:.o=.d)
HEADOBJS = $(addprefix src/,$(HPPFILES:.hpp=.hpp.gch))
RCOBJECTS = $(RESOURCES:.rc=.o)

DEBUG_LVL ?= NONE

CLEANUPS ?=
CLEANUPS += $(RCOBJECTS)
CLEANUPS += $(COBJECTS)
CLEANUPS += $(OBJECTS)
CLEANUPS += $(DEPFILES)
CLEANUPS += $(HEADOBJS)
CLEANUPS += $(LIBSASS_LIB)
CLEANUPS += .build-config

all: $(BUILD)

debug: debug-static

debug-static: LDFLAGS := -g $(filter-out -O2,$(LDFLAGS))
debug-static: CFLAGS := -g -DDEBUG -DDEBUG_LVL="$(DEBUG_LVL)" $(filter-out -O2,$(CFLAGS))
debug-static: CXXFLAGS := -g -DDEBUG -DDEBUG_LVL="$(DEBUG_LVL)" $(filter-out -O2,$(CXXFLAGS))
debug-static: static

debug-shared: LDFLAGS := -g $(filter-out -O2,$(LDFLAGS))
debug-shared: CFLAGS := -g -DDEBUG -DDEBUG_LVL="$(DEBUG_LVL)" $(filter-out -O2,$(CFLAGS))
debug-shared: CXXFLAGS := -g -DDEBUG -DDEBUG_LVL="$(DEBUG_LVL)" $(filter-out -O2,$(CXXFLAGS))
debug-shared: shared

lib:
	$(MKDIR) lib

bin:
	$(MKDIR) bin

lib/libsass.a: $(COBJECTS) $(OBJECTS) | lib
	$(RM) $@
	$(AR) rcvs $@ $(COBJECTS) $(OBJECTS)

lib/libsass.so: $(COBJECTS) $(OBJECTS) | lib
	$(CXX) -shared $(LDFLAGS) -o $@ $(COBJECTS) $(OBJECTS) $(LDLIBS)

lib/libsass.dylib: $(COBJECTS) $(OBJECTS) | lib
	$(CXX) -shared $(LDFLAGS) -o $@ $(COBJECTS) $(OBJECTS) $(LDLIBS) \
	-install_name @rpath/libsass.dylib

lib/libsass.dll: $(COBJECTS) $(OBJECTS) $(RCOBJECTS) | lib
	$(CXX) $(LDFLAGS) $(COBJECTS) $(OBJECTS) $(RCOBJECTS) $(LDLIBS) -shared -o $@ \
	-Wl,--subsystem,windows,--out-implib,lib/libsass.dll.a,--output-def,lib/libsass.dll.def

$(RCOBJECTS): %.o: %.rc
	$(WINDRES) -i $< -o $@

$(OBJECTS): %.o: %.cpp .build-config
	$(CXX) $(CXXFLAGS) -MMD -MP -c -o $@ $<

$(COBJECTS): %.o: %.c .build-config
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

$(HEADOBJS): %.hpp.gch: %.hpp .build-config
	$(CXX) $(CXXFLAGS) -x c++-header -c -o $@ $<

# GNU make writes identical flag values for both recipe shells.
define BUILD_CONFIG
CC=$(CC)
CXX=$(CXX)
CFLAGS=$(CFLAGS)
CXXFLAGS=$(CXXFLAGS)
LDFLAGS=$(LDFLAGS)
BUILD=$(BUILD)
endef
.build-config: FORCE
	$(file >$@.tmp,$(BUILD_CONFIG))
ifeq ($(CMD_SHELL),)
	@if test -e $@; then \
		cmp -s $@.tmp $@; status=$$?; \
		if test $$status -eq 0; then $(RM) $@.tmp; \
		elif test $$status -eq 1; then mv $@.tmp $@; \
		else exit $$status; fi; \
	else mv $@.tmp $@; fi
else
	@if exist "$@" (fc /b "$@.tmp" "$@" >nul & if errorlevel 2 (exit /b 1) else if errorlevel 1 (move /y "$@.tmp" "$@" >nul) else (del /q "$@.tmp")) else (move /y "$@.tmp" "$@" >nul)
endif

FORCE:

%: %.o static
	$(CXX) $(CXXFLAGS) -o $@ $+ $(LDFLAGS) $(LDLIBS)

install: install-$(BUILD)

static: $(STATICLIB)
shared: $(SHAREDLIB)

$(DESTDIR)$(PREFIX):
	$(MKDIR) $(DESTDIR)$(PREFIX)

$(DESTDIR)$(PREFIX)/lib: | $(DESTDIR)$(PREFIX)
	$(MKDIR) $(DESTDIR)$(PREFIX)/lib

$(DESTDIR)$(PREFIX)/include: | $(DESTDIR)$(PREFIX)
	$(MKDIR) $(DESTDIR)$(PREFIX)/include

$(DESTDIR)$(PREFIX)/include/sass: | $(DESTDIR)$(PREFIX)/include
	$(MKDIR) $(DESTDIR)$(PREFIX)/include/sass

$(DESTDIR)$(PREFIX)/include/%.h: include/%.h \
                                 | $(DESTDIR)$(PREFIX)/include/sass
	$(INSTALL) -v -m0644 "$<" "$@"

install-headers: $(DESTDIR)$(PREFIX)/include/sass.h \
                 $(DESTDIR)$(PREFIX)/include/sass/base.h \
                 $(DESTDIR)$(PREFIX)/include/sass/compiler.h \
                 $(DESTDIR)$(PREFIX)/include/sass/enums.h \
                 $(DESTDIR)$(PREFIX)/include/sass/error.h \
                 $(DESTDIR)$(PREFIX)/include/sass/function.h \
                 $(DESTDIR)$(PREFIX)/include/sass/fwdecl.h \
                 $(DESTDIR)$(PREFIX)/include/sass/getopt.h \
                 $(DESTDIR)$(PREFIX)/include/sass/hrx.h \
                 $(DESTDIR)$(PREFIX)/include/sass/vfs.h \
                 $(DESTDIR)$(PREFIX)/include/sass/import.h \
                 $(DESTDIR)$(PREFIX)/include/sass/importer.h \
                 $(DESTDIR)$(PREFIX)/include/sass/traces.h \
                 $(DESTDIR)$(PREFIX)/include/sass/values.h \
                 $(DESTDIR)$(PREFIX)/include/sass/variable.h \
                 $(DESTDIR)$(PREFIX)/include/sass/version.h

$(DESTDIR)$(PREFIX)/lib/%.a: lib/%.a \
                             | $(DESTDIR)$(PREFIX)/lib
	@$(INSTALL) -v -m0755 "$<" "$@"

$(DESTDIR)$(PREFIX)/lib/%.so: lib/%.so \
                             | $(DESTDIR)$(PREFIX)/lib
	@$(INSTALL) -v -m0755 "$<" "$@"

$(DESTDIR)$(PREFIX)/lib/%.dll: lib/%.dll \
                               | $(DESTDIR)$(PREFIX)/lib
	@$(INSTALL) -v -m0755 "$<" "$@"

$(DESTDIR)$(PREFIX)/lib/%.dylib: lib/%.dylib \
                               | $(DESTDIR)$(PREFIX)/lib
	@$(INSTALL) -v -m0755 "$<" "$@"

install-static: $(DESTDIR)$(PREFIX)/lib/libsass.a \
                install-headers

install-shared: $(DESTDIR)$(PREFIX)/$(SHAREDLIB) \
                install-headers

$(SASSC_BIN): $(BUILD)
	$(MAKE) -C $(SASS_SASSC_PATH) build-$(BUILD)

sassc: $(SASSC_BIN)
	$(SASSC_BIN) -v

version: $(SASSC_BIN)
	$(SASSC_BIN) -v

HRX_EXE := bin/hrx-util$(if $(filter Windows,$(UNAME)),.exe,)
$(HRX_EXE): utils/hrx.cpp utils/hrx_filesystem.hpp lib/libsass.a | bin
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< lib/libsass.a $(LDLIBS)
hrx hrx-util: $(HRX_EXE)

$(DESTDIR)$(PREFIX)/bin: | $(DESTDIR)$(PREFIX)
	$(MKDIR) "$(if $(CMD_SHELL),$(subst /,\,$@),$@)"

install-hrx-util: $(HRX_EXE) | $(DESTDIR)$(PREFIX)/bin
	$(INSTALL) -v -m0755 "$(HRX_EXE)" "$(DESTDIR)$(PREFIX)/bin/$(notdir $(HRX_EXE))"

SPEC_NATIVE_EXE := bin/test-specs$(if $(filter Windows,$(UNAME)),.exe,)
SPEC_NATIVE_OBJ := bin/test-specs.o
CLEANUPS += $(HRX_EXE) $(SPEC_NATIVE_EXE) $(SPEC_NATIVE_OBJ) bin/test-specs.d
$(SPEC_NATIVE_OBJ): utils/sass_spec.cpp utils/hrx_filesystem.hpp utils/progress.hpp utils/text_diff.hpp .build-config | bin
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -pthread -MMD -MP -c -o $@ $<
$(SPEC_NATIVE_EXE): $(SPEC_NATIVE_OBJ) lib/libsass.a
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $@ $< lib/libsass.a -pthread $(LDLIBS)
spec spec-native: $(SPEC_NATIVE_EXE)
SASS_TEST_TIMEOUT ?=
test-spec-native: $(SPEC_NATIVE_EXE)
	$(if $(CMD_SHELL),$(subst /,\,$(SPEC_NATIVE_EXE)),$(SPEC_NATIVE_EXE)) --root test/spec-runner-fixtures --jobs 4 $(if $(strip $(SASS_TEST_TIMEOUT)),--timeout "$(SASS_TEST_TIMEOUT)")

SASS_SPEC_JOBS ?= $(or $(patsubst -j%,%,$(filter -j%,$(MAKEFLAGS))),1)
SASS_SPEC_ARGS ?=
test-full: SASS_SPEC_MODE = --run-todo
test-probe: SASS_SPEC_MODE = --probe-todo
test-specs test-full test-probe: $(SPEC_NATIVE_EXE)
	$(if $(CMD_SHELL),$(subst /,\,$(SPEC_NATIVE_EXE)),$(SPEC_NATIVE_EXE)) --root "$(SASS_SPEC_PATH)/spec" --jobs $(SASS_SPEC_JOBS) $(if $(strip $(SASS_TEST_TIMEOUT)),--timeout "$(SASS_TEST_TIMEOUT)") $(SASS_SPEC_MODE) $(SASS_SPEC_ARGS)

# Sequence the aggregates so recursive native builds cannot rewrite the archive
# while the spec executable is linking.
test: test-native
	+$(MAKE) test-specs SHELL="$(SHELL)" .SHELLFLAGS="$(.SHELLFLAGS)"

test-native: $(if $(LIBSASS_TEST_LIB),,$(if $(filter 1,$(DEBUG)),debug-static,static))
	+$(MAKE) -C test test LIBSASS_TEST_READY=1 SHELL="$(SHELL)" .SHELLFLAGS="$(.SHELLFLAGS)"

$(SASS_SPEC_PATH):
	git clone https://github.com/mgreter/sass-spec-ng --branch libsass-ng $(SASS_SPEC_PATH)

clean-objects:
	$(RM) lib/*.a lib/*.so lib/*.dll lib/*.dylib lib/*.la
clean: clean-objects
	$(RM) $(CLEANUPS)

clean-all: clean
	$(MAKE) -C $(SASS_SASSC_PATH) clean SASS_LIBSASS_PATH=

lib-file: lib-file-$(BUILD)
lib-opts: lib-opts-$(BUILD)

lib-file-static:
	@echo $(LIB_STATIC)
lib-file-shared:
	@echo $(LIB_SHARED)
lib-opts-static:
	@echo -L"$(SASS_LIBSASS_PATH)/lib"
lib-opts-shared:
	@echo -L"$(SASS_LIBSASS_PATH)/lib -lsass"

.PHONY: all static shared sassc hrx hrx-util spec spec-native \
        version install-headers \
        clean clean-all clean-objects \
        debug debug-static debug-shared \
        install install-static install-shared install-hrx-util \
        lib-opts lib-opts-shared lib-opts-static \
        lib-file lib-file-shared lib-file-static \
        test test-native test-specs test-spec-native test-full test-probe
.PHONY: FORCE
.DELETE_ON_ERROR:

-include $(DEPFILES) bin/test-specs.d
endif
