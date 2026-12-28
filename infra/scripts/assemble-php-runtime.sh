#!/usr/bin/env bash
# Assemble the final filesystem from Ubuntu's installed files. No forced package removal.
set -euo pipefail
version=${1:?PHP version required}
sqlite=${2:-0}
case "$sqlite" in 0|1) ;; *) echo 'KING_WITH_SQLITE must be 0 or 1' >&2; exit 1;; esac
root=/king-root
mkdir -p "$root"/{etc,usr/bin,usr/lib,usr/local/bin,var/lib/dpkg/info,workspace,run,tmp,var/lib/php/sessions}
chmod 1777 "$root/tmp"
chmod 1733 "$root/var/lib/php/sessions"
ln -s usr/bin "$root/bin"
ln -s usr/lib "$root/lib"
ln -s /usr/bin/php "$root/usr/local/bin/php"
ln -s "php$version" "$root/usr/bin/php"

if [[ $sqlite == 1 && $version == 8.6 ]]; then echo "Optional SQLite requires the PHP 8.5 build" >&2; exit 1; fi
# Modules are loaded dynamically. Keep CLI settings, but exclude XSL as in prior releases.
ext=$(php -n -r 'echo ini_get("extension_dir");')
cli=/etc/php/$version/cli
mkdir -p "$root$cli/conf.d"
cp "$cli/php.ini" "$root$cli/"
for ini in "$cli"/conf.d/*.ini; do
    [[ -f "$ini" ]] || continue
    case "$ini" in
        *-xsl.ini|*/zz-king.ini) continue ;;
        *sqlite*.ini) if [[ $sqlite == 0 ]]; then continue; fi ;;
    esac
    cp -L "$ini" "$root$cli/conf.d/"
done
echo 'extension=/opt/king/package/modules/king.so' >"$root$cli/conf.d/zz-king.ini"
cp -a --parents /opt/king/package "$root"
files=("/usr/bin/php$version" /usr/bin/{env,dirname,bash,dash})
for module in "$ext"/*.so; do
    [[ -f "$module" ]] || continue
    case "$module" in
        */xsl.so) continue ;;
        *sqlite*.so) if [[ $sqlite == 0 ]]; then continue; fi ;;
    esac
    files+=("$module")
done
ln -s dash "$root/usr/bin/sh"
# Include the loader and transitive shared objects on the target architecture.
ldd "${files[@]}" /opt/king/package/{modules/king,runtime/liblsquic}.so > /tmp/king-libs
if grep 'not found' /tmp/king-libs; then exit 1; fi
awk '$2=="=>" && $3~/^\// {print $3} $1~/^\// && NF==2 {print $1}' /tmp/king-libs | sort -u >/tmp/king-paths
while read -r lib; do
    case "$lib" in
        /opt/king/*) continue ;;
        /lib/*) lib=/usr$lib ;;
    esac
    files+=("$lib")
done </tmp/king-paths
cp -L --parents "${files[@]}" "$root"

# TLS trust, name resolution, timezone, character conversion and dynamically loaded providers.
cp -a --parents /etc/{passwd,group,nsswitch.conf,ssl,ld.so.cache} /usr/share/{ca-certificates,zoneinfo} \
    /usr/lib/*-linux-gnu/{gconv,ossl-modules,libnss_dns.so.2,libnss_files.so.2} "$root"
for path in /etc/{localtime,timezone,services,protocols,gai.conf,host.conf} /usr/lib/locale /usr/lib/ssl /usr/lib/os-release /etc/os-release /etc/lsb-release; do
    if [[ -e "$path" ]]; then cp -a --parents "$path" "$root"; fi
done

# Retain the package records and copyright notices of the files actually shipped.
find "$root" -type f -printf '/%P\n' >/tmp/king-inventory
realpath "${files[@]}" >>/tmp/king-inventory
awk 'NR==FNR {files[$0]=1;next} $0 in files {print FILENAME;nextfile}' \
    /tmp/king-inventory /var/lib/dpkg/info/*.list >/tmp/king-owners
while read -r list; do
    name=${list##*/}
    name=${name%.list}
    package=${name%%:*}
    dpkg-query -s "$name" >>"$root/var/lib/dpkg/status"
    echo >>"$root/var/lib/dpkg/status"
    cp -L --parents "/usr/share/doc/$package/copyright" "$root"
    awk 'NR==FNR {files[$0]=1;next} $0 in files' /tmp/king-inventory "$list" >"$root$list"
done </tmp/king-owners
