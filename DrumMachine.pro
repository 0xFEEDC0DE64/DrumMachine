QT += core multimedia gui widgets network concurrent sql

CONFIG += c++latest link_pkgconfig
PKGCONFIG += taglib

QMAKE_CXXFLAGS += -Werror=all
release: QMAKE_CXXFLAGS_RELEASE -= -O1
release: QMAKE_CXXFLAGS_RELEASE -= -O2
release: QMAKE_CXXFLAGS_RELEASE += -O3 -ffast-math -march=native -mtune=native

LIBS += -lrtmidi -lportaudio

DEFINES += QT_DEPRECATED_WARNINGS QT_DISABLE_DEPRECATED_BEFORE=0x060000

SOURCES += \
    audiodecoder.cpp \
    audioeffects.cpp \
    audiofilesmodel.cpp \
    audioformat.cpp \
    audiopeaklevels.cpp \
    audioplayer.cpp \
    drummachinesettings.cpp \
    drumpadfilesmodel.cpp \
    drumpadjsonconverters.cpp \
    drumpadpresets.cpp \
    drumpadpresetsmodel.cpp \
    drumpadpresettagsmodel.cpp \
    graphrenderer.cpp \
    jsonconverters.cpp \
    loopstationfilesmodel.cpp \
    loopstationjsonconverters.cpp \
    loopstationpresets.cpp \
    loopstationpresetsmodel.cpp \
    loopstationpresettagsmodel.cpp \
    main.cpp \
    midicontainers.cpp \
    midiinwrapper.cpp \
    midilearnsetting.cpp \
    midioutwrapper.cpp \
    previewstream.cpp \
    stepsequencer.cpp \
    synthisizer.cpp \
    trackmetadata.cpp \
    treetotableproxymodel.cpp \
    widgets/audiopreviewwidget.cpp \
    widgets/bankmixerwidget.cpp \
    widgets/continuouscontrols.cpp \
    widgets/djwidget.cpp \
    widgets/drumpadpresetdetailwidget.cpp \
    widgets/drumpadsampleswidget.cpp \
    widgets/drumpadsamplewidget.cpp \
    widgets/drumpadsequencerwidget.cpp \
    widgets/drumpadsettingsdialog.cpp \
    widgets/drumpadwidget.cpp \
    widgets/imagepropertywidget.cpp \
    widgets/loopstationpresetdetailwidget.cpp \
    widgets/loopstationsampleswidget.cpp \
    widgets/loopstationsamplewidget.cpp \
    widgets/loopstationsettingsdialog.cpp \
    widgets/loopstationwidget.cpp \
    widgets/mainwindow.cpp \
    widgets/midibutton.cpp \
    widgets/miditabwidget.cpp \
    widgets/peakmeter.cpp \
    widgets/previewwidget.cpp \
    widgets/scratchwidget.cpp \
    widgets/settingsdialog.cpp \
    widgets/stepgridwidget.cpp \
    widgets/synthisizerwidget.cpp \
    widgets/trackdeck.cpp \
    widgets/trackheaderwidget.cpp

HEADERS += \
    audiodecoder.h \
    audioeffects.h \
    audiofilesmodel.h \
    audioformat.h \
    audiopeaklevels.h \
    audioplayer.h \
    drummachinesettings.h \
    drumpadfilesmodel.h \
    drumpadjsonconverters.h \
    drumpadpresets.h \
    drumpadpresetsmodel.h \
    drumpadpresettagsmodel.h \
    graphrenderer.h \
    jsonconverters.h \
    loopstationfilesmodel.h \
    loopstationjsonconverters.h \
    loopstationpresets.h \
    loopstationpresetsmodel.h \
    loopstationpresettagsmodel.h \
    midicontainers.h \
    midiinwrapper.h \
    midilearnsetting.h \
    midioutwrapper.h \
    previewstream.h \
    stepsequencer.h \
    synthisizer.h \
    trackmetadata.h \
    treetotableproxymodel.h \
    widgets/audiopreviewwidget.h \
    widgets/bankmixerwidget.h \
    widgets/continuouscontrols.h \
    widgets/djwidget.h \
    widgets/drumpadpresetdetailwidget.h \
    widgets/drumpadsampleswidget.h \
    widgets/drumpadsamplewidget.h \
    widgets/drumpadsequencerwidget.h \
    widgets/drumpadsettingsdialog.h \
    widgets/drumpadwidget.h \
    widgets/imagepropertywidget.h \
    widgets/loopstationpresetdetailwidget.h \
    widgets/loopstationsampleswidget.h \
    widgets/loopstationsamplewidget.h \
    widgets/loopstationsettingsdialog.h \
    widgets/loopstationwidget.h \
    widgets/mainwindow.h \
    widgets/midibutton.h \
    widgets/miditabwidget.h \
    widgets/peakmeter.h \
    widgets/previewwidget.h \
    widgets/scratchwidget.h \
    widgets/settingsdialog.h \
    widgets/stepgridwidget.h \
    widgets/synthisizerwidget.h \
    widgets/trackdeck.h \
    widgets/trackheaderwidget.h

FORMS += \
    widgets/djwidget.ui \
    widgets/drumpadpresetdetailwidget.ui \
    widgets/drumpadsampleswidget.ui \
    widgets/drumpadsamplewidget.ui \
    widgets/drumpadsequencerwidget.ui \
    widgets/drumpadsettingsdialog.ui \
    widgets/drumpadwidget.ui \
    widgets/loopstationpresetdetailwidget.ui \
    widgets/loopstationsampleswidget.ui \
    widgets/loopstationsamplewidget.ui \
    widgets/loopstationsettingsdialog.ui \
    widgets/loopstationwidget.ui \
    widgets/mainwindow.ui \
    widgets/settingsdialog.ui \
    widgets/synthisizerwidget.ui \
    widgets/trackdeck.ui
