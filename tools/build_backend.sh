#!/usr/bin/env bash
set -euo pipefail

RUN_TESTS=0
PACKAGE=0
VERSION="0.1.0"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --run-tests) RUN_TESTS=1; shift ;;
    --package) PACKAGE=1; shift ;;
    --version) VERSION="$2"; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--run-tests] [--package] [--version 0.1.0]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 1 ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BACKEND_DIR="$REPO_ROOT/game/backend"
cd "$BACKEND_DIR"

if [[ -f package-lock.json ]]; then
  npm ci
else
  npm install
fi

npm run build

if [[ "$RUN_TESTS" -eq 1 ]]; then
  npm test
fi

if [[ "$PACKAGE" -eq 1 ]]; then
  DIST_ROOT="$REPO_ROOT/dist"
  STAGE_DIR="$DIST_ROOT/backend/ironline-ops-backend"
  rm -rf "$STAGE_DIR"
  mkdir -p "$STAGE_DIR"
  cp -a dist "$STAGE_DIR/dist"
  cp package.json package-lock.json tsconfig.json "$STAGE_DIR/"
  if [[ -d "$REPO_ROOT/infrastructure" ]]; then
    cp -a "$REPO_ROOT/infrastructure" "$STAGE_DIR/infrastructure"
  fi
  if [[ -f "$REPO_ROOT/LICENSE" ]]; then
    cp "$REPO_ROOT/LICENSE" "$STAGE_DIR/"
  fi
  TAR_NAME="ironline-ops-${VERSION}-backend-nestjs.tar.gz"
  TAR_PATH="$DIST_ROOT/$TAR_NAME"
  tar -czf "$TAR_PATH" -C "$DIST_ROOT/backend" "ironline-ops-backend"
  SHA="$(sha256sum "$TAR_PATH" | awk '{print $1}')"
  printf '%s  %s\n' "$SHA" "$TAR_NAME" > "${TAR_PATH}.sha256"
  echo "Packaged Backend release: $TAR_PATH (SHA256: $SHA)"
fi
