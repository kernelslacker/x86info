SHELL = /bin/sh

include ../flags.mk

CFLAGS = -I. -I../include $(COMMON_CFLAGS) -MMD -MP

LDFLAGS = -Wl,-z,relro,-z,now

.DELETE_ON_ERROR:

all: lsmsr

BUILD_FLAGS = obj/build-flags
quote = '$(subst ','"'"',$(1))'

.PHONY: FORCE
FORCE:

# Keep the stamp's timestamp when the effective build options match.
$(BUILD_FLAGS): FORCE
	@mkdir -p $(@D)
	@tmp=$@.$$$$; trap 'rm -f "$$tmp"' EXIT; \
		printf '%s\n' $(call quote,$(CC)) $(call quote,$(CFLAGS)) \
		    $(call quote,$(LDFLAGS)) > "$$tmp" && \
		{ cmp -s "$$tmp" $@ || mv -f "$$tmp" $@; }

LSMSR_TMP_HEADERS=AMD_k8.h \
	AMD_fam10h.h \
	AMD_fam11h.h \
	AMD_fam12h.h \
	AMD_fam14h.h \
	AMD_fam15h.h \
	generic_msr.h

%.h: %.regs createheader.py
	@python3 createheader.py $< `basename $< .regs` >$@

LSMSR_LOCAL_OBJS = lsmsr.o lsmsr-opts.o
LSMSR_OBJS = $(LSMSR_LOCAL_OBJS) \
	obj/cpuid.o obj/signature.o obj/vendor.o \
	obj/cpuid-linux.o obj/cpudev-linux.o obj/havecpuid.o

obj/%.o: ../%.c ../flags.mk $(BUILD_FLAGS)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

-include $(LSMSR_OBJS:%.o=%.d)

lsmsr.c: $(LSMSR_TMP_HEADERS)

lsmsr.o: $(LSMSR_TMP_HEADERS)
$(LSMSR_LOCAL_OBJS): ../flags.mk $(BUILD_FLAGS)

lsmsr: $(LSMSR_TMP_HEADERS) $(LSMSR_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o lsmsr $(LSMSR_OBJS)


clean:
	@rm -rf obj
	@rm -f $(LSMSR_LOCAL_OBJS) $(LSMSR_LOCAL_OBJS:.o=.d)
	@find . -name "*~" -exec rm {} \;
	@rm -f lsmsr $(LSMSR_TMP_HEADERS)
	@rm -f core.*

