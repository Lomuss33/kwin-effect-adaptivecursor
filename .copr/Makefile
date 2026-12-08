# SPDX-FileCopyrightText: 2026 Lovro Music
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fedora COPR custom make_srpm entry point.
# Builds a clean source tarball and COPR-ready SRPM into $(outdir).

SPEC ?= packaging/kwin-effect-adaptivecursor.spec
outdir ?= $(CURDIR)/_rpm-build/SRPMS

NAME := $(shell awk '/^Name:/{print $$2; exit}' "$(SPEC)")
VERSION := $(shell awk '/^Version:/{print $$2; exit}' "$(SPEC)")
ARCHIVE_PREFIX := adaptive-cursor-effect-$(VERSION)/
TARBALL_NAME := $(NAME)-$(VERSION).tar.gz

.PHONY: srpm

srpm:
	@mkdir -p "$(outdir)"
	@workdir="$$(mktemp -d)" && \
	trap 'rm -rf "$$workdir"' EXIT && \
	mkdir -p "$$workdir/SOURCES" "$$workdir/SPECS" "$$workdir/SRPMS" && \
	sed 's/^%global copr_build 0/%global copr_build 1/' "$(SPEC)" > "$$workdir/SPECS/$(NAME).spec" && \
	if git rev-parse --is-inside-work-tree >/dev/null 2>&1; then \
		git archive --format=tar.gz --prefix="$(ARCHIVE_PREFIX)" HEAD -o "$$workdir/SOURCES/$(TARBALL_NAME)"; \
	else \
		tar --exclude='./.git' --exclude='./_rpm-build' --exclude='./build' --exclude='./dist' \
			--transform='s,^\.,$(ARCHIVE_PREFIX:%/=%),' \
			-czf "$$workdir/SOURCES/$(TARBALL_NAME)" .; \
	fi && \
	rpmbuild --define "_topdir $$workdir" -bs "$$workdir/SPECS/$(NAME).spec" && \
	cp -f "$$workdir"/SRPMS/*.src.rpm "$(outdir)/" && \
	echo "Generated COPR SRPM in $(outdir)"
