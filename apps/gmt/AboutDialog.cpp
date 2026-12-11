#include "AboutDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLibraryInfo>
#include <QPushButton>
#include <QStyle>
#include <QSysInfo>
#include <QVBoxLayout>
#include <QtGlobal>

// CMake configure sırasında üretilen sürüm bilgisi (qmake ile derlenirse yoktur)
#if defined(__has_include)
#  if __has_include("BuildInfo.h")
#    include "BuildInfo.h"
#  endif
#  if __has_include("BuildStamp.h")
#    include "BuildStamp.h"
#  endif
#endif

#ifndef GMT_VERSION_STR
#  define GMT_VERSION_STR "?"
#endif
#ifndef GMT_BUILD_TIMESTAMP
#  define GMT_BUILD_TIMESTAMP __DATE__ " " __TIME__
#endif

namespace {
// Derleyici adı ve sürümü önişlemciden alınır: hangi derleyici bu dosyayı derlediyse o yazılır.
QString compilerString()
{
#if defined(__clang__) && (defined(__MINGW64__) || defined(__MINGW32__))
    return QStringLiteral("LLVM-MinGW Clang %1.%2.%3").arg(__clang_major__).arg(__clang_minor__).arg(__clang_patchlevel__);
#elif defined(__clang__) && defined(_MSC_VER)
    return QStringLiteral("clang-cl %1.%2.%3").arg(__clang_major__).arg(__clang_minor__).arg(__clang_patchlevel__);
#elif defined(__clang__)
    return QStringLiteral("Clang %1.%2.%3").arg(__clang_major__).arg(__clang_minor__).arg(__clang_patchlevel__);
#elif defined(__MINGW64__) || defined(__MINGW32__)
    return QStringLiteral("MinGW-w64 GCC %1.%2.%3").arg(__GNUC__).arg(__GNUC_MINOR__).arg(__GNUC_PATCHLEVEL__);
#elif defined(__GNUC__)
    return QStringLiteral("GCC %1.%2.%3").arg(__GNUC__).arg(__GNUC_MINOR__).arg(__GNUC_PATCHLEVEL__);
#elif defined(_MSC_VER)
    // _MSC_FULL_VER örn. 194435207 → 19.44.35207
    return QStringLiteral("MSVC %1.%2.%3").arg(_MSC_FULL_VER / 10000000).arg((_MSC_FULL_VER / 100000) % 100)
        .arg(_MSC_FULL_VER % 100000);
#else
    return QStringLiteral("bilinmeyen derleyici");
#endif
}

QString cppStandard()
{
#if defined(_MSVC_LANG)
    const long v = _MSVC_LANG;
#else
    const long v = __cplusplus;
#endif
    if (v > 202002L) return QStringLiteral("C++23");
    if (v >= 202002L) return QStringLiteral("C++20");
    if (v >= 201703L) return QStringLiteral("C++17");
    return QStringLiteral("C++%1").arg(v);
}
} // namespace

namespace gmt {

QString appVersion() { return QStringLiteral(GMT_VERSION_STR); }

QVector<QPair<QString, QString>> buildInfo()
{
    QVector<QPair<QString, QString>> r;
    auto add = [&](const QString &k, const QString &v) { r.append({k, v}); };

    add(QObject::tr("Uygulama sürümü"), appVersion());
    add(QObject::tr("Derleme zamanı"), QStringLiteral(GMT_BUILD_TIMESTAMP));
#ifdef GMT_BUILD_TYPE
    add(QObject::tr("Derleme türü"), QString::fromUtf8(GMT_BUILD_TYPE));
#endif
    add(QObject::tr("Derleyici"), compilerString());
#ifdef GMT_COMPILER_ID
    add(QObject::tr("Derleyici (CMake)"), QStringLiteral(GMT_COMPILER_ID " " GMT_COMPILER_VERSION));
#endif
    add(QObject::tr("C++ standardı"), cppStandard());
    add(QObject::tr("Qt (derlendiği)"), QStringLiteral(QT_VERSION_STR));
    add(QObject::tr("Qt (çalışan)"), QString::fromLatin1(qVersion()));
#if QT_VERSION >= QT_VERSION_CHECK(5, 3, 0)
    add(QObject::tr("Qt derlemesi"), QString::fromLatin1(QLibraryInfo::build()));
#endif
#ifdef GMT_CMAKE_VERSION
    add(QObject::tr("CMake"), QStringLiteral(GMT_CMAKE_VERSION " (" GMT_CMAKE_GENERATOR ")"));
    add(QObject::tr("Hedef sistem"), QStringLiteral(GMT_TARGET_SYSTEM));
#else
    add(QObject::tr("Derleme sistemi"), QStringLiteral("qmake"));
#endif
    add(QObject::tr("İkili ABI"), QSysInfo::buildAbi());
    add(QObject::tr("Çalışan sistem"), QSysInfo::prettyProductName() + QStringLiteral(" (")
                                           + QSysInfo::currentCpuArchitecture() + QLatin1Char(')'));
    return r;
}

QString buildInfoText()
{
    QString s = QStringLiteral("GMT — Ground Maintenance Tool\n");
    for (const auto &p : buildInfo())
        s += p.first + QStringLiteral(": ") + p.second + QLatin1Char('\n');
    return s;
}

} // namespace gmt

AboutDialog::AboutDialog(const QString &historyPath, QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("GMT hakkında"));
    auto *v = new QVBoxLayout(this);

    auto *head = new QHBoxLayout;
    auto *icon = new QLabel;
    icon->setPixmap(style()->standardIcon(QStyle::SP_DriveNetIcon).pixmap(48, 48));
    auto *title = new QLabel(tr("<span style='font-size:16pt;font-weight:bold'>GMT — Ground Maintenance Tool</span><br>"
                                "Sürüm %1 · CCP 2.1 / CAN servis aracı").arg(gmt::appVersion()));
    head->addWidget(icon);
    head->addWidget(title, 1);
    v->addLayout(head);

    auto *box = new QGroupBox(tr("Derleme bilgisi"));
    auto *form = new QFormLayout(box);
    for (const auto &p : gmt::buildInfo()) {
        auto *val = new QLabel(p.second.toHtmlEscaped());
        val->setTextInteractionFlags(Qt::TextSelectableByMouse);
        val->setObjectName(QStringLiteral("info_") + p.first);
        form->addRow(p.first + QLatin1Char(':'), val);
    }
    v->addWidget(box);

    auto *notes = new QLabel(tr("Admin işlemleri: kalibrasyon güncelleme, sayaç sıfırlama, kayıt silme, yazılım güncelleme.<br>"
                                "Geçmiş dosyası: %1").arg(QDir::toNativeSeparators(historyPath).toHtmlEscaped()));
    notes->setWordWrap(true);
    notes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    v->addWidget(notes);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Kapat"));
    QPushButton *copy = buttons->addButton(tr("Bilgileri kopyala"), QDialogButtonBox::ActionRole);
    connect(copy, &QPushButton::clicked, this, [copy] {
        QApplication::clipboard()->setText(gmt::buildInfoText());
        copy->setText(QObject::tr("Kopyalandı ✓"));
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(buttons);
}
