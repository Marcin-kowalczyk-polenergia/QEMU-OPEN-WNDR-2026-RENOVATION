# SPDX-License-Identifier: MIT
# The router links these parts of json-c 0.16, Nettle 3.8.1 and libevent 2.1.12.
CC := mipsel-linux-gnu-gcc
AR := mipsel-linux-gnu-ar
out := ../../build/libraries
inc := $(out)/deps/usr/include
lib := $(out)/deps/usr/lib/mipsel-linux-gnu
CFLAGS := -march=mips32 -mabi=32 -O2 -fstack-protector-strong -D_FORTIFY_SOURCE=2 -I.
json := arraylist json_object json_tokener json_util linkhash printbuf random_seed strerror_override
nettle := hmac hmac-sha256 memeql-sec memxor pbkdf2 pbkdf2-hmac-sha256 sha256 \
          sha256-compress sha256-meta write-be32
event := buffer bufferevent bufferevent_filter bufferevent_pair bufferevent_ratelim \
         bufferevent_sock event evmap evthread evutil evutil_rand evutil_time \
         listener log strlcpy select poll epoll signal http
.PHONY: all headers
all: headers $(lib)/libjson-c.a $(lib)/libevent.a $(lib)/libnettle.a

headers:
	while read -r file path; do install -Dm644 "$$file" "$(inc)/$$path" || exit 1; done < ../management/headers

$(lib)/libjson-c.a: $(addprefix $(out)/json-c/,$(addsuffix .o,$(json)))
$(lib)/libnettle.a: $(addprefix $(out)/nettle/,$(addsuffix .o,$(nettle)))
$(lib)/libevent.a: $(addprefix $(out)/libevent/,$(addsuffix .o,$(event)))
$(lib)/%.a:
	mkdir -p $(@D)
	$(AR) rcs $@ $^

$(out)/json-c/%.o: CFLAGS += -D_GNU_SOURCE -DJSON_C_DLL -D_REENTRANT -fPIC -ffunction-sections -fdata-sections
$(out)/nettle/%.o: CFLAGS += -DHAVE_CONFIG_H -fPIC
$(out)/libevent/%.o: CFLAGS += -DHAVE_CONFIG_H -Icompat -Iinclude -fno-strict-aliasing
$(out)/%.o: %.c
	mkdir -p $(@D)
	cd $(<D) && $(CC) $(CFLAGS) -c $(<F) -o $(abspath $@)
