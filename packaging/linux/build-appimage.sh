#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_ROOT="${ROOT_DIR}/build/appimage"
RELEASE_DIR="${ROOT_DIR}/build/release"
TOOLS_DIR="${BUILD_ROOT}/tools"
PACKAGE_VERSION="${VERSION:-2.0.0}"
PACKAGE_SUFFIX="${PACKAGE_SUFFIX:-ubuntu1604}"

LINUXDEPLOY_VERSION="1-alpha-20251107-1"
LINUXDEPLOY_SHA256="c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"

if [[ "${SKIP_APT:-0}" != "1" ]]; then
    # Prevent package post-install scripts from trying to start host services
    # inside the build container.
    printf '#!/bin/sh\nexit 101\n' > /usr/sbin/policy-rc.d
    chmod +x /usr/sbin/policy-rc.d

    export DEBIAN_FRONTEND=noninteractive
    apt-get update
    apt-get -f install -y
    apt-get install -y --no-install-recommends \
        build-essential \
        ca-certificates \
        curl \
        file \
        libgl1-mesa-dev \
        libusb-1.0-0 \
        libx11-xcb1 \
        libxkbcommon-x11-0 \
        qt5-default \
        qtbase5-dev \
        qtbase5-dev-tools
fi

mkdir -p "${TOOLS_DIR}" "${RELEASE_DIR}"

download_tool() {
    local url="$1"
    local checksum="$2"
    local output="$3"

    if [[ -f "${output}" ]] && \
            printf '%s  %s\n' "${checksum}" "${output}" | sha256sum -c - >/dev/null 2>&1; then
        return
    fi

    curl -fL --retry 3 --connect-timeout 20 -o "${output}" "${url}"
    printf '%s  %s\n' "${checksum}" "${output}" | sha256sum -c -
    chmod +x "${output}"
}

download_tool \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/${LINUXDEPLOY_VERSION}/linuxdeploy-x86_64.AppImage" \
    "${LINUXDEPLOY_SHA256}" \
    "${TOOLS_DIR}/linuxdeploy-x86_64.AppImage"

mkdir -p "${BUILD_ROOT}/qmake"
cd "${BUILD_ROOT}/qmake"

QMAKE_BIN="${QMAKE:-}"
if [[ -z "${QMAKE_BIN}" ]]; then
    QMAKE_BIN="$(command -v qmake)"
fi

"${QMAKE_BIN}" "${ROOT_DIR}/QtGpioControl.pro" "CONFIG+=release"
make -j"$(nproc)"

APP_DIR="$(mktemp -d "${BUILD_ROOT}/AppDir.XXXXXX")"
mkdir -p \
    "${APP_DIR}/usr/bin" \
    "${APP_DIR}/usr/plugins/platforms" \
    "${APP_DIR}/usr/share/doc/qtgpiocontrol/licenses/font"
cp "${ROOT_DIR}/packaging/linux/README-Linux.txt" \
    "${APP_DIR}/usr/share/doc/qtgpiocontrol/"
cp "${ROOT_DIR}/assets/licenses/"*.txt \
    "${APP_DIR}/usr/share/doc/qtgpiocontrol/licenses/"
cp "${ROOT_DIR}/assets/fonts/NOTICE.txt" \
    "${ROOT_DIR}/assets/fonts/LICENSE-Apache-2.0.txt" \
    "${APP_DIR}/usr/share/doc/qtgpiocontrol/licenses/font/"

QT_PLUGIN_DIR="$("${QMAKE_BIN}" -query QT_INSTALL_PLUGINS)"
XCB_PLATFORM_PLUGIN="${QT_PLUGIN_DIR}/platforms/libqxcb.so"
if [[ ! -f "${XCB_PLATFORM_PLUGIN}" ]]; then
    echo "Qt xcb platform plugin was not found at ${XCB_PLATFORM_PLUGIN}" >&2
    exit 1
fi
cp "${XCB_PLATFORM_PLUGIN}" "${APP_DIR}/usr/plugins/platforms/"
printf '[Paths]\nPrefix = ../\nPlugins = plugins\n' \
    > "${APP_DIR}/usr/bin/qt.conf"

export APPIMAGE_EXTRACT_AND_RUN=1
export ARCH=x86_64
export LINUXDEPLOY_OUTPUT_VERSION="${PACKAGE_VERSION}"
export QMAKE="${QMAKE_BIN}"
unset VERSION

LIBUSB_LIBRARY="$(ldconfig -p 2>/dev/null \
    | awk '/libusb-1\.0\.so\.0 .*=>/ && !found { print $NF; found = 1 }')"
if [[ -z "${LIBUSB_LIBRARY}" || ! -f "${LIBUSB_LIBRARY}" ]]; then
    echo "libusb-1.0.so.0 was not found by ldconfig" >&2
    exit 1
fi

cd "${BUILD_ROOT}"
"${TOOLS_DIR}/linuxdeploy-x86_64.AppImage" \
    --appimage-extract-and-run \
    --appdir "${APP_DIR}" \
    --executable "${BUILD_ROOT}/qmake/QtGpioControl" \
    --desktop-file "${ROOT_DIR}/packaging/linux/QtGpioControl.desktop" \
    --icon-file "${ROOT_DIR}/assets/icons/qtgpiocontrol.png" \
    --library "${LIBUSB_LIBRARY}" \
    --deploy-deps-only "${APP_DIR}/usr/plugins/platforms/libqxcb.so" \
    --output appimage

GENERATED_APPIMAGE="$(find "${BUILD_ROOT}" -maxdepth 1 -type f -name '*.AppImage' | head -n 1)"
if [[ -z "${GENERATED_APPIMAGE}" ]]; then
    echo "linuxdeploy did not create an AppImage" >&2
    exit 1
fi

OUTPUT_NAME="QtGpioControl-${PACKAGE_VERSION}-${PACKAGE_SUFFIX}-x86_64.AppImage"
mv "${GENERATED_APPIMAGE}" "${RELEASE_DIR}/${OUTPUT_NAME}"
chmod +x "${RELEASE_DIR}/${OUTPUT_NAME}"

# Keep vendor communication libraries replaceable next to the AppImage.
# They are intentionally not embedded into the AppImage filesystem.
mkdir -p \
    "${RELEASE_DIR}/lib/hid/linux64" \
    "${RELEASE_DIR}/lib/winusb/linux64"
cp "${ROOT_DIR}/lib/hid/linux64/libgpiopwn.so" \
    "${RELEASE_DIR}/lib/hid/linux64/"
cp "${ROOT_DIR}/lib/winusb/linux64/libgpiopwn.so" \
    "${RELEASE_DIR}/lib/winusb/linux64/"
cp "${ROOT_DIR}/packaging/linux/README-Linux.txt" "${RELEASE_DIR}/"

LIB_ARCHIVE="QtGpioControl-${PACKAGE_VERSION}-${PACKAGE_SUFFIX}-linux64-libs.tar.gz"
tar -C "${RELEASE_DIR}" -czf "${RELEASE_DIR}/${LIB_ARCHIVE}" \
    lib README-Linux.txt

BUNDLE_BASENAME="QtGpioControl-${PACKAGE_VERSION}-${PACKAGE_SUFFIX}-x86_64"
BUNDLE_ROOT="$(mktemp -d "${BUILD_ROOT}/bundle.XXXXXX")"
BUNDLE_DIR="${BUNDLE_ROOT}/${BUNDLE_BASENAME}"
mkdir -p "${BUNDLE_DIR}"
cp "${RELEASE_DIR}/${OUTPUT_NAME}" "${BUNDLE_DIR}/"
cp "${RELEASE_DIR}/README-Linux.txt" "${BUNDLE_DIR}/"
cp -a "${RELEASE_DIR}/lib" "${BUNDLE_DIR}/"

BUNDLE_ARCHIVE="${BUNDLE_BASENAME}.tar.gz"
tar -C "${BUNDLE_ROOT}" -czf "${RELEASE_DIR}/${BUNDLE_ARCHIVE}" \
    "${BUNDLE_BASENAME}"

printf 'Created %s\n' "${RELEASE_DIR}/${OUTPUT_NAME}"
printf 'Created %s\n' "${RELEASE_DIR}/${LIB_ARCHIVE}"
printf 'Created %s\n' "${RELEASE_DIR}/${BUNDLE_ARCHIVE}"
