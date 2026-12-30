# SPDX-License-Identifier: MIT
# curl uses the 0.9.7f shared libraries. Tor and the OpenSSL command use 1.0.1c.
include services/objects.mk
S := build/services
WW := $(S)/ww/openssl
CURL := $(S)/ww/curl-7.23.1/source
FEB := $(S)/new/openssl-1.0.1c
JUNE := $(S)/june
TOR := $(S)/new/tor-0.2.4.21
CLIENTS := $(S)/clients
RUNTIME := $(CURDIR)/system/uclibc/work
CROSS := $(RUNTIME)/compiler/bin/mipsel-linux-uclibc-
LIBPATH := -B$(CURDIR)/$(S)/support/ -Wl,-rpath-link,$(RUNTIME)/guest/lib
EVENT := $(CLIENTS)/libevent-2.0.21-stable/libevent-2.0.so.5.1.9
ZLIB := $(S)/zlib/libz.so.1.2.8
PROGRAMS := $(addprefix $(S)/bin/,curl openssl tor tor-gencert tor-resolve)
.PHONY: services
services: $(PROGRAMS) $(CLIENTS)/.built

# Only the archives unpacked by sources.sh and clients.sh belong to this build.
# Adding a standalone package must leave the historical objects in place.
legacy_archives := curl-7.23.1 libevent-2.0.21-stable openssl-0.9.7f openssl-1.0.1c \
                   polipo tor-0.2.4.21 zlib-1.2.3 zlib-1.2.8
$(S)/.prepared: build/.support $(addprefix services/src/,$(addsuffix .tar.gz,$(legacy_archives))) \
               services/sources.sh services/portable.sh \
               services/clients.sh services/runtime.sh services/configure.awk services/headers.tsv \
               services/system-headers $(wildcard services/*.h services/*.defs services/*.build)
	rm -rf $(S)
	bash services/sources.sh "$(CURDIR)/services/src" "$(CURDIR)/$(S)"
	bash services/portable.sh "$(CURDIR)/$(S)"
	bash services/runtime.sh "$(CURDIR)/$(S)/support"
	bash services/clients.sh "$(CURDIR)/services/src" "$(CURDIR)/$(S)"
	mkdir -p $(S)/bin
	touch $@

$(CLIENTS)/.built: $(S)/.prepared services/clients.mk services/client-debug.sh \
                   $(wildcard services/helpers/*.c services/wol/*.c)
	cp -u services/helpers/*.c $(CLIENTS)/helpers/
	cp -u services/wol/*.c $(CLIENTS)/wol/
	$(submake) -C $(CLIENTS) -f $(CURDIR)/services/clients.mk
	touch $@

# Only these objects encode the different build date or installation prefix.
# In each archive preserve the 2014 member order, including repeated basenames.
dated := crypto/cversion.o crypto/engine/eng_list.o crypto/x509/x509_def.o
june_crypto := $(foreach o,$(FEB_libcrypto_a),$(if $(filter $(dated),$(o)),$(JUNE),$(FEB))/$(o))
WW_objs := $(addprefix $(WW)/,$(WW_libcrypto_a) $(WW_libssl_a))
CURL_objs := $(addprefix $(CURL)/,$(CURL_libcurl_a) $(CURL_curl))
FEB_objs := $(addprefix $(FEB)/,$(FEB_libcrypto_a) $(FEB_libssl_a))
JUNE_objs := $(addprefix $(JUNE)/,$(dated) $(JUNE_openssl))
define compile
$($(1)_objs): $($(1))/%: $(S)/.prepared services/compile.sh
	bash services/compile.sh "$(CURDIR)/$(S)" $(1) $$*
endef
$(foreach name,WW CURL FEB JUNE,$(eval $(call compile,$(name))))

ZPARTS := adler32 crc32 deflate infback inffast inflate inftrees trees zutil compress uncompr gzclose gzlib gzread gzwrite
ZOBJS := $(addprefix $(S)/zlib/,$(addsuffix .lo,$(ZPARTS)))
$(ZOBJS): $(S)/%: $(S)/.prepared services/debug.sh
	bash services/debug.sh "$(CURDIR)/$(S)" $*
$(ZLIB): $(ZOBJS)
	$(CROSS)gcc $(LIBPATH) -shared -Wl,-soname,libz.so.1,--version-script,$(S)/new/zlib-1.2.8/zlib.map \
	    -O3 -fPIC -o $@ $^ -lc

TORLIBS := libtor.a libor.a libor-crypto.a libcurve25519_donna.a libor-event.a
TOR_objs := $(foreach a,$(TORLIBS),$(TOR_$(subst -,_,$(basename $(a)))_a)) \
            $(TOR_tor) $(TOR_tor_resolve) $(TOR_tor_gencert)
$(addprefix $(TOR)/,$(TOR_objs)): $(TOR)/%: $(S)/.prepared services/debug.sh
	bash services/debug.sh "$(CURDIR)/$(S)" $*

$(WW)/libcrypto.a: $(addprefix $(WW)/,$(WW_libcrypto_a))
$(WW)/libssl.a: $(addprefix $(WW)/,$(WW_libssl_a))
$(FEB)/libcrypto.a: $(addprefix $(FEB)/,$(FEB_libcrypto_a))
$(FEB)/libssl.a: $(addprefix $(FEB)/,$(FEB_libssl_a))
$(JUNE)/libcrypto.a: $(june_crypto)
$(CURL)/libcurl.a: $(addprefix $(CURL)/,$(CURL_libcurl_a))
$(TOR)/libtor.a: $(addprefix $(TOR)/,$(TOR_libtor_a))
$(TOR)/libor.a: $(addprefix $(TOR)/,$(TOR_libor_a))
$(TOR)/libor-crypto.a: $(addprefix $(TOR)/,$(TOR_libor_crypto_a))
$(TOR)/libcurve25519_donna.a: $(addprefix $(TOR)/,$(TOR_libcurve25519_donna_a))
$(TOR)/libor-event.a: $(addprefix $(TOR)/,$(TOR_libor_event_a))
$(addprefix $(TOR)/,$(TORLIBS)) $(WW)/libcrypto.a $(WW)/libssl.a $(FEB)/libcrypto.a \
  $(FEB)/libssl.a $(JUNE)/libcrypto.a $(CURL)/libcurl.a: services/objects.mk
	rm -f $@
	$(CROSS)ar rcs $@ $(filter %.o,$^)

$(S)/bin/libcrypto.so.0.9.7: $(WW)/libcrypto.a
$(S)/bin/libssl.so.0.9.7: $(WW)/libssl.a $(S)/bin/libcrypto.so.0.9.7
$(S)/bin/lib%.so.0.9.7:
	$(CROSS)ld -shared -o $(WW)/lib$*.so -soname=$(@F) -Bsymbolic --whole-archive $< \
	    --no-whole-archive -L$(WW) $(if $(filter ssl,$*),-lcrypto) -L$(S)/support \
	    -L$(RUNTIME)/guest/lib -ldl -lgcc_s -lc
	$(CROSS)strip -o $@ $(WW)/lib$*.so
$(S)/bin/curl: $(addprefix $(CURL)/,$(CURL_curl)) $(CURL)/libcurl.a $(S)/bin/libssl.so.0.9.7
	$(CROSS)gcc $(LIBPATH) -Os -L$(WW) -o $(CURL)/curl $(filter %.o %.a,$^) -lssl -lcrypto
	$(CROSS)strip -o $@ $(CURL)/curl

$(S)/bin/openssl: $(addprefix $(JUNE)/,$(JUNE_openssl)) $(JUNE)/libcrypto.a $(FEB)/libssl.a
	$(CROSS)gcc $(LIBPATH) -O -o $@ $(filter %.o,$^) $(FEB)/libssl.a $(JUNE)/libcrypto.a

$(EVENT): | $(CLIENTS)/.built
# Link against the same libevent that is installed in /usr/lib.
TORLINK := $(CROSS)gcc -g -O2 -fPIE -pie $(LIBPATH)
$(S)/bin/tor: $(addprefix $(TOR)/,$(TOR_tor) $(TORLIBS)) $(ZLIB) $(EVENT) $(FEB)/libssl.a $(FEB)/libcrypto.a
	$(TORLINK) -o $@ $(filter $(TOR)/%,$^) $(ZLIB) -lm $(EVENT) $(FEB)/libssl.a $(FEB)/libcrypto.a -lpthread -ldl
$(S)/bin/tor-gencert: $(addprefix $(TOR)/,$(TOR_tor_gencert) libor.a libor-crypto.a libcurve25519_donna.a) \
                       $(ZLIB) $(FEB)/libssl.a $(FEB)/libcrypto.a
	$(TORLINK) -o $@ $(filter $(TOR)/%,$^) -lm $(ZLIB) $(FEB)/libssl.a $(FEB)/libcrypto.a -lpthread -ldl
$(S)/bin/tor-resolve: $(addprefix $(TOR)/,$(TOR_tor_resolve) libor.a)
	$(TORLINK) -o $@ $^ -lm -lpthread -ldl
