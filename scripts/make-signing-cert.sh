#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Miloslav Brada <email@miloslavbrada.cz>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Makes the project's own code signing certificate for the Windows installer, once: a
# self-signed certificate for "Miloslav Brada", RSA 3072, valid for ten years, good for
# signing code only (extended key usage codeSigning, CA:FALSE), so it can neither issue
# other certificates nor stand for a website.
#
# The private key stays outside the repository, in $PK_SIGN_DIR (~/.config/prokrustes-signing
# by default, readable by its owner only): key.pem, and signing.pfx with its password in
# pfx-password for the CI. Keep a copy of that folder somewhere safe; whoever has the key can
# sign programs that computers trusting the certificate accept as Prokrustes's.
# The public certificate goes into packaging/windows/Prokrustes-code-signing.cer, which the
# website and every release offer to those who want Windows to check the signature.
#
#   scripts/make-signing-cert.sh           makes the key and the certificate (never replaces them)
#   scripts/make-signing-cert.sh --github  also stores the PFX and its password as the
#                                          repository secrets WINDOWS_SIGNING_PFX and
#                                          WINDOWS_SIGNING_PASSWORD, which packages.yml uses
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
dir=${PK_SIGN_DIR:-$HOME/.config/prokrustes-signing}
public=$root/packaging/windows/Prokrustes-code-signing.cer
days=3653 # ten years, leap days included

if [[ -e $dir/key.pem ]]; then
    echo "The key exists already in $dir: kept."
else
    umask 077
    mkdir -p "$dir"
    config=$(mktemp)
    trap 'rm -f "$config"' EXIT
    cat > "$config" <<'EOF'
[req]
distinguished_name = dn
x509_extensions = ext
prompt = no
utf8 = yes
string_mask = utf8only

[dn]
CN = Miloslav Brada
C = CZ

[ext]
basicConstraints = critical, CA:FALSE
keyUsage = critical, digitalSignature
extendedKeyUsage = codeSigning
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid
EOF
    openssl req -x509 -new -newkey rsa:3072 -sha256 -days "$days" -noenc \
        -config "$config" -keyout "$dir/key.pem" -out "$dir/cert.pem" 2>/dev/null
    openssl rand -base64 33 > "$dir/pfx-password"
    openssl pkcs12 -export -inkey "$dir/key.pem" -in "$dir/cert.pem" \
        -name "Prokrustes code signing" -passout "file:$dir/pfx-password" \
        -out "$dir/signing.pfx"
    chmod 600 "$dir"/*
fi

openssl x509 -in "$dir/cert.pem" -outform DER -out "$public"
chmod 644 "$public"
openssl x509 -in "$public" -inform DER -noout -subject -startdate -enddate -fingerprint -sha1
openssl x509 -in "$public" -inform DER -noout -fingerprint -sha256

if [[ ${1:-} == --github ]]; then
    base64 -w0 "$dir/signing.pfx" | gh secret set WINDOWS_SIGNING_PFX
    tr -d '\n' < "$dir/pfx-password" | gh secret set WINDOWS_SIGNING_PASSWORD
fi
