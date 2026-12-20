# Development environment for Ember: the compiler and tools that CI uses, plus the libraries
# that games need to run from the container.

# The same compiler image as in .github/workflows/tests.yml
FROM gcc:16

# apt-get has no terminal during the build and would try to ask questions
ENV DEBIAN_FRONTEND=noninteractive

# Raylib is built with the X11 and OpenGL headers and loads libpulse at run time to play audio
RUN apt-get update \
 && apt-get install -y --no-install-recommends ninja-build libx11-dev libxrandr-dev \
    libxinerama-dev libxcursor-dev libxi-dev libgl-dev libpulse0 \
 && rm -rf /var/lib/apt/lists/*

# The Debian package of CMake is older than the version Ember requires
RUN curl -fsSL --retry 5 --retry-delay 5 \
    https://github.com/Kitware/CMake/releases/download/v4.2.3/cmake-4.2.3-linux-x86_64.tar.gz \
    | tar -xz --strip-components=1 -C /usr/local

# The presets call the compiler g++-16, the image installs it as g++
RUN ln -s "$(command -v g++)" /usr/local/bin/g++-16

# Documentation site (docs/site/build.sh). The Debian package of Doxygen is too old to read C++
# modules, so the release from the Doxygen project is used.
RUN curl -fsSL --retry 5 --retry-delay 5 \
    https://github.com/doxygen/doxygen/releases/download/Release_1_18_0/doxygen-1.18.0.linux.bin.tar.gz \
    | tar -xz --strip-components=2 -C /usr/local/bin doxygen-1.18.0/bin/doxygen
COPY docs-requirements.txt /tmp/docs-requirements.txt
RUN apt-get update \
 && apt-get install -y --no-install-recommends python3-venv \
 && rm -rf /var/lib/apt/lists/* \
 && python3 -m venv /opt/docs \
 && /opt/docs/bin/pip install --no-cache-dir -r /tmp/docs-requirements.txt
ENV PATH="/opt/docs/bin:${PATH}"
