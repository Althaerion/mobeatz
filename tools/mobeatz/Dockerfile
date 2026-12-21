# Test images of Mobeatz, built by tools/mobeatz/test.sh:
#   qt       Qt 5.15.2 for Linux with everything the C++ and QML tests and the screenshots need
#   android  JDK, Android SDK and the Qt classes the Android unit tests compile against

FROM ubuntu:24.04 AS aqt
RUN apt-get update && apt-get install -y --no-install-recommends python3-pip && rm -rf /var/lib/apt/lists/*
RUN pip install --break-system-packages --no-cache-dir aqtinstall==3.3.0

FROM aqt AS qt-linux
RUN aqt install-qt linux desktop 5.15.2 gcc_64 -m qtcharts qtnetworkauth --outputdir /opt/qt

FROM ubuntu:24.04 AS qt
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        build-essential ca-certificates ccache git mold python3 time \
        libgl-dev libglu1-mesa-dev libgl1-mesa-dri libegl1 xvfb \
        libfontconfig1 libfreetype6 libdbus-1-3 libglib2.0-0t64 libnss3 zlib1g-dev \
        libx11-xcb1 libxkbcommon-x11-0 libxcb-cursor0 libxcb-glx0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
        libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-shm0 libxcb-sync1 libxcb-util1 libxcb-xfixes0 \
        libxcb-xinerama0 libxcb-xkb1 libxcomposite1 libxi6 libxtst6 \
        libpulse-mainloop-glib0 libgstreamer1.0-0 libgstreamer-plugins-base1.0-0 \
        fonts-roboto-unhinted fonts-noto-color-emoji \
    && rm -rf /var/lib/apt/lists/*
COPY --from=qt-linux /opt/qt/5.15.2/gcc_64 /opt/qt/5.15.2/gcc_64
ENV PATH=/opt/qt/5.15.2/gcc_64/bin:/usr/lib/ccache:$PATH LANG=C.UTF-8

# The submodules, at the commits the repository pins; test.sh passes them in.
ARG QTHTTPSERVER_COMMIT
ARG SMTPCLIENT_COMMIT
ARG GOOGLETEST_COMMIT
COPY http_parser /tmp/http_parser
RUN fetch() { git init -q "$1" && git -C "$1" fetch -q --depth 1 "$2" "$3" && git -C "$1" checkout -q FETCH_HEAD; } \
    && fetch /opt/deps/src/smtpclient https://github.com/cagnulein/SmtpClient-for-Qt.git "$SMTPCLIENT_COMMIT" \
    && fetch /opt/deps/tst/googletest https://github.com/google/googletest.git "$GOOGLETEST_COMMIT" \
    && fetch /tmp/qthttpserver https://github.com/qt-labs/qthttpserver.git "$QTHTTPSERVER_COMMIT" \
    && cp /tmp/http_parser/* /tmp/qthttpserver/src/3rdparty/http-parser/ \
    && cd /tmp/qthttpserver && qmake && make -j4 && make install \
    && rm -rf /tmp/qthttpserver /tmp/http_parser /root/.cache /root/.ccache

FROM aqt AS qt-android
RUN aqt install-qt linux android 5.15.0 android --outputdir /opt/qt

FROM ubuntu:24.04 AS android
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates curl openjdk-17-jdk-headless python3 unzip \
    && rm -rf /var/lib/apt/lists/*
ENV LANG=C.UTF-8 ANDROID_HOME=/opt/android-sdk QT_ANDROID_DIR=/opt/qt-android PATH=/opt/gradle-9.3.1/bin:$PATH
RUN curl -fsSL -o /tmp/tools.zip https://dl.google.com/android/repository/commandlinetools-linux-13114758_latest.zip \
    && unzip -q /tmp/tools.zip -d /tmp && mkdir -p $ANDROID_HOME \
    && yes | /tmp/cmdline-tools/bin/sdkmanager --sdk_root=$ANDROID_HOME --licenses > /dev/null \
    && /tmp/cmdline-tools/bin/sdkmanager --sdk_root=$ANDROID_HOME "platforms;android-37.0" "build-tools;36.0.0" > /dev/null \
    && ln -s android-37.0 $ANDROID_HOME/platforms/android-37 \
    && curl -fsSL -o /tmp/gradle.zip https://services.gradle.org/distributions/gradle-9.3.1-bin.zip \
    && unzip -q /tmp/gradle.zip -d /opt && rm -rf /tmp/*
COPY --from=qt-android /opt/qt/5.15.0/android/jar $QT_ANDROID_DIR/jar
COPY --from=qt-android /opt/qt/5.15.0/android/src/android/java $QT_ANDROID_DIR/src/android/java
COPY qt_android_jar $QT_ANDROID_DIR/jar
# The libraries the project needs, as a read-only cache for all working copies. This only saves
# downloads: whatever is missing here is fetched later, so a failure of the tests is of no interest.
COPY android /tmp/android
RUN mkdir /tmp/gradle && printf 'org.gradle.jvmargs=-Xmx2g\nkotlin.compiler.execution.strategy=in-process\n' > /tmp/gradle/gradle.properties \
    && (gradle -g /tmp/gradle --no-daemon -p /tmp/android testDebugUnitTest --continue || true) \
    && mkdir -p /opt/gradle-cache && mv /tmp/gradle/caches/modules-2 /opt/gradle-cache/ \
    && rm -rf /opt/gradle-cache/modules-2/*.lock /opt/gradle-cache/modules-2/gc.properties /tmp/*
ENV GRADLE_RO_DEP_CACHE=/opt/gradle-cache
