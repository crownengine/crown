#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2012-2026 Daniele Bartolini et al.

set -euo pipefail

. scripts/dist/version.sh

INDEXNOW_KEY=c528121deb668a5915ffb9d07ad32902

# Ignore Sphinx navigation, version banners and footer dates.
indexnow_pages() {
	local rev=$1 url hash
	git grep -hoE '<loc>https://docs\.crownengine\.org/html/latest/[^<]+\.html</loc>' "$rev" -- html/latest/sitemap.xml |
	sed 's/<[^>]*>//g' | sort -u | while read -r url; do
		hash=$(git show "$rev:${url#https://docs.crownengine.org/}" |
			sed -n '/<meta name="description"/p; /itemprop="articleBody"/,/<footer>/p' |
			git hash-object --stdin) || return 1
		echo "$hash $url"
	done
}

indexnow() {
	local old new urls payload attempt live status
	old=$(indexnow_pages "$PREVIOUS") || return 1
	new=$(indexnow_pages gh-pages) || return 1

	# Unchanged pairs occur twice. Collapse both versions of an edited URL.
	urls=$(printf '%s\n' "$old" "$new" | sort | uniq -u | cut -d' ' -f2 | sort -u) || return 1
	[ -n "$urls" ] || return 0
	echo "IndexNow URLs:"
	echo "$urls"
	payload=$(jq -Rn --arg key "$INDEXNOW_KEY" '{host:"docs.crownengine.org", key:$key, urlList:[inputs]}' <<< "$urls") || return 1

	for attempt in {1..30}; do
		live=$(curl -fsS --max-time 5 "https://docs.crownengine.org/deployment.txt?v=$LATEST_TREE-$attempt")
		[ "$live" = "$LATEST_TREE" ] && break
		sleep 10
	done
	[ "$live" = "$LATEST_TREE" ] || return 1

	status=$(curl -sS --retry 2 --max-time 10 -o /dev/null -w '%{http_code}' \
		-H 'Content-Type: application/json' -d "$payload" https://api.indexnow.org/indexnow) || return 1
	echo "IndexNow HTTP $status"
	[ "$status" = 200 ] || [ "$status" = 202 ]
}

NOCONFIRM=0
PUSH=0
ARGS=()

while [ $# -gt 0 ]; do
	case "$1" in
	-h|--help)
		echo "Usage: $0 [options] [version]"
		echo ""
		echo "Options:"
		echo "  --noconfirm  Skip any user confirmations."
		echo "  --push       Push changes to remote."
		echo ""
		exit 0
		;;
	--noconfirm)
		NOCONFIRM=1
		shift
		;;
	--push)
		PUSH=1
		shift
		;;
	-*)
		echo "Unknown option $1"
		exit 1
		;;
	*)
		ARGS+=("$1")
		shift
		;;
	esac
done

set -- "${ARGS[@]}"

VERSION=${1-}
VERSION_PATCH=$(crown_version_patch)
if [ -z "${VERSION}" ]; then
	VERSION=$(crown_version)
	VERSION_DIR=v$(crown_version_major).$(crown_version_minor).0
elif [ "${VERSION}" = "master" ]; then
	VERSION="master"
	VERSION_DIR="master"
else
	echo "Invalid version name"
	exit 1
fi

if [ "${NOCONFIRM}" -eq 0 ]; then
	echo "Docs \`${VERSION}\` will be released"
	echo "Continue? [y/N]"
	read -r answer
	if [ "${answer}" != "y" ] && [ "${answer}" != "Y" ]; then
		echo "Bye."
		exit;
	fi
fi

# Build docs.
make clean
make docs

# Update gh-pages branch.
git checkout gh-pages
rm -rf html/"${VERSION_DIR}"
mkdir html/"${VERSION_DIR}"
cp -r build/docs/html/* html/"${VERSION_DIR}"

git add html/"${VERSION_DIR}"

# Update 'latest' only in stable releases.
if [ "${VERSION}" != "master" ]; then
	rm -rf html/latest
	mkdir html/latest
	cp -r build/docs/html/* html/latest
	git add html/latest

	LATEST_TREE=$(git write-tree --prefix=html/latest/)
	echo "$INDEXNOW_KEY" > "$INDEXNOW_KEY.txt"
	echo "$LATEST_TREE" > deployment.txt
	git add "$INDEXNOW_KEY.txt" deployment.txt
fi

# Commit changes.
git commit -m "Docs ${VERSION}" || exit 0

if [ "${PUSH}" -eq 1 ]; then
	PREVIOUS=$(git rev-parse origin/gh-pages)
	git push origin gh-pages
	if [ "${VERSION}" != "master" ]; then
		indexnow || echo "Warning: IndexNow notification failed." >&2
	fi
fi
