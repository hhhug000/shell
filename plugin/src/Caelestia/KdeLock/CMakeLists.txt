# Loaded by KDE's screen locker rather than the shell, so it has nothing in it but this
qml_module(caelestia-kdelock
    URI Caelestia.KdeLock
    SOURCES
        locklink.cpp
    LIBRARIES
        Qt::DBus
)
