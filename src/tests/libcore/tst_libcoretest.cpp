#include <QString>
#include <QCoreApplication>
#include <QtTest>
#include <QJSEngine>
#include <QJSValue>
#include "../../libcore/certificatetrust.h"
#include "../../libcore/exception.h"
#include "../../libcore/configuration.h"
#include "../../libcore/commandprocessor.h"
#include "../../libcore/core.h"
#include "../../libcore/generic.h"
#include "../../libcore/resources.h"
#include "../../libcore/scrollback.h"
#include "../../libcore/scripting/scriptextension.h"
#include <QTemporaryDir>

class LibcoreTest : public QObject
{
        Q_OBJECT

    public:
        LibcoreTest();

    protected:
        void syntaxCheck(QString path);

    private Q_SLOTS:
        void initTestCase();
        void cleanupTestCase();
        void testCaseGenericBool();
        void testCaseEmbeddedScriptSyntaxCheck();
        void testCaseCertificateFingerprint();
        void testCaseCertificateTrust();
        void testCaseScriptLoadFailure_data();
        void testCaseScriptLoadFailure();
};

// Self-signed certificate for irc.example.org
static const char *test_certificate =
    "-----BEGIN CERTIFICATE-----\n"
    "MIIBazCCARCgAwIBAgIULyaer6YMor3mhbh67eyWg3EpIRIwCgYIKoZIzj0EAwIw\n"
    "GjEYMBYGA1UEAwwPaXJjLmV4YW1wbGUub3JnMCAXDTI2MTIyNTE3MDE0NloYDzIx\n"
    "MjYxMjAxMTcwMTQ2WjAaMRgwFgYDVQQDDA9pcmMuZXhhbXBsZS5vcmcwWTATBgcq\n"
    "hkjOPQIBBggqhkjOPQMBBwNCAARP/XkaoR3WtUsqAFcGP7a3DOBC+bYGKTMQatcr\n"
    "P7EcCrTRsXyIG/49FbqzpWViO52bYMYIZFGSJNgxrxCvO/09ozIwMDAdBgNVHQ4E\n"
    "FgQU9WQKgUybbhjqaXzt0yL4IyXdJOowDwYDVR0TAQH/BAUwAwEB/zAKBggqhkjO\n"
    "PQQDAgNJADBGAiEAw0gI2+0KgGHiD3rC5t7MtftHZgks2GYAmTTfHiPo9G4CIQCE\n"
    "OF/CbGEm30DzBF8mv1Ddbk8Pxkr68jwX4WHkTtE5bA==\n"
    "-----END CERTIFICATE-----\n";
static const QString test_fingerprint = "D9:62:07:C8:0D:7B:81:33:B5:FF:6D:D7:23:CF:55:77:1D:FB:A5:21:85:08:05:54:97:65:D6:10:09:9F:1C:1A";

LibcoreTest::LibcoreTest()
{
    QCoreApplication::setApplicationName("grumpy_test");
}

void LibcoreTest::syntaxCheck(QString path)
{
    QJSEngine syntax_check;
    QJSValue result = syntax_check.evaluate(GrumpyIRC::Resources::GetSource(path), path);
    if (result.isError())
    {
        qWarning() << path + ": l" + result.property("lineNumber").toString() + " c" +
                      result.property("columnNumber").toString() + ": " + result.toString();
    }
    QVERIFY2(!result.isError(), "syntax check");
}

void LibcoreTest::initTestCase()
{
}

void LibcoreTest::cleanupTestCase()
{
}

void LibcoreTest::testCaseGenericBool()
{
    QVERIFY2(GrumpyIRC::Generic::Bool2String(true).toLower() == QString("true"), "Check results of bool 2 string");
    QVERIFY2(GrumpyIRC::Generic::Bool2String(false).toLower() == QString("false"), "Check results of bool 2 string");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("TRUE") == true, "Check results of string 2 bool");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("fucking string") == false, "Check results of string 2 bool");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("fucking string", true) == true, "Check results of string 2 bool");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("fucking string") == false, "Check results of string 2 bool");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("true") == true, "Check results of string 2 bool");
    QVERIFY2(GrumpyIRC::Generic::String2Bool("false") == false, "Check results of string 2 bool");
    QVERIFY2(true, "Failure");
}

void LibcoreTest::testCaseEmbeddedScriptSyntaxCheck()
{
    syntaxCheck("/grumpy_core/ecma/libirc.js");
    syntaxCheck("/grumpy_core/ecma/grumpy.js");
}

void LibcoreTest::testCaseCertificateFingerprint()
{
    using namespace GrumpyIRC;
    QSslCertificate certificate(test_certificate);
    QVERIFY(!certificate.isNull());
    QCOMPARE(CertificateTrust::GetFingerprint(certificate), test_fingerprint);
    QVERIFY(CertificateTrust::GetFingerprint(QSslCertificate()).isEmpty());
    // Different formats of same fingerprint
    QCOMPARE(CertificateTrust::NormalizeFingerprint(" " + test_fingerprint.toLower() + " "), test_fingerprint);
    QCOMPARE(CertificateTrust::NormalizeFingerprint(QString(test_fingerprint).remove(":")), test_fingerprint);
    // Invalid fingerprints
    QVERIFY(CertificateTrust::NormalizeFingerprint("").isEmpty());
    QVERIFY(CertificateTrust::NormalizeFingerprint(test_fingerprint.left(59)).isEmpty());
    QVERIFY(CertificateTrust::NormalizeFingerprint(QString(64, 'x')).isEmpty());
}

void LibcoreTest::testCaseCertificateTrust()
{
    using namespace GrumpyIRC;
    QSslCertificate certificate(test_certificate);
    Configuration configuration;
    // Nothing is trusted by default
    QVERIFY(!CertificateTrust::IsTrusted(&configuration, "irc.example.org", 6697, certificate));
    configuration.SetValue(CertificateTrust::GetConfigurationKey("irc.example.org", 6697), test_fingerprint);
    QVERIFY(CertificateTrust::IsTrusted(&configuration, "irc.example.org", 6697, certificate));
    QVERIFY(CertificateTrust::IsTrusted(&configuration, "IRC.example.org", 6697, certificate));
    // Trust is valid only for that one server and certificate
    QVERIFY(!CertificateTrust::IsTrusted(&configuration, "irc.example.org", 6698, certificate));
    QVERIFY(!CertificateTrust::IsTrusted(&configuration, "irc.example.net", 6697, certificate));
    QVERIFY(!CertificateTrust::IsTrusted(&configuration, "irc.example.org", 6697, QSslCertificate()));
    configuration.SetValue(CertificateTrust::GetConfigurationKey("irc.example.org", 6697), QString(64, 'A'));
    QVERIFY(!CertificateTrust::IsTrusted(&configuration, "irc.example.org", 6697, certificate));
    // Checks can be disabled completely
    configuration.SetValue(GRUMPY_CFG_SSL_IGNORE_ERRORS, true);
    QVERIFY(CertificateTrust::IsTrusted(&configuration, "irc.example.net", 6697, certificate));
}

//! Script which creates everything that needs to be cleaned up when it's deleted
static QString testScript(const QString &name, const QString &init_result, const QString &is_working = "true")
{
    return "function ext_init()\n"
           "{\n"
           "    grumpy.register_cmd('ut_command', 'ut_function');\n"
           "    grumpy.register_hook('shutdown', 'ut_function');\n"
           "    grumpy.create_timer(1, 'ut_function');\n"
           "    grumpy_scrollback.create(0, 'ut_window');\n"
           "    " + init_result + "\n"
           "}\n"
           "function ut_function() { }\n"
           "function ext_is_working() { return " + is_working + "; }\n"
           "function ext_get_info() { return { name: '" + name + "', author: 'ut', description: 'ut', version: '1' }; }\n";
}

void LibcoreTest::testCaseScriptLoadFailure_data()
{
    QTest::addColumn<QString>("source");
    QTest::newRow("syntax error") << "function ( {";
    QTest::newRow("empty") << "";
    QTest::newRow("not working") << testScript("ut_script", "return true;", "false");
    QTest::newRow("no name") << testScript("", "return true;");
    QTest::newRow("ext_init returns false") << testScript("ut_script", "return false;");
    QTest::newRow("ext_init returns nothing") << testScript("ut_script", "");
    QTest::newRow("ext_init throws exception") << testScript("ut_script", "missing_function(); return true;");
}

void LibcoreTest::testCaseScriptLoadFailure()
{
    using namespace GrumpyIRC;
    QFETCH(QString, source);
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Core core;
    core.InitCfg(home.path());
    const auto windows = Scrollback::ScrollbackList.size();

    QString error;
    ScriptExtension *script = new ScriptExtension();
    QVERIFY(!script->LoadSrc("ut.js", source, &error));
    QVERIFY(!error.isEmpty());
    // Script is already removed from the lists here, it doesn't depend on the caller
    QVERIFY(ScriptExtension::GetExtensions().isEmpty());
    delete script;

    // Nothing what belonged to it can be left
    QVERIFY(ScriptExtension::GetExtensions().isEmpty());
    QVERIFY(!ScriptExtension::GetExtensionByName("ut_script"));
    QVERIFY(!ScriptExtension::GetExtensionByPath("ut.js"));
    QVERIFY(core.GetExtensions().isEmpty());
    QVERIFY(!core.GetCommandProcessor()->Exists("ut_command"));
    QCOMPARE(Scrollback::ScrollbackList.size(), windows);
    QTest::qWait(10);

    // Corrected version of the script can be loaded
    script = new ScriptExtension();
    QVERIFY2(script->LoadSrc("ut.js", testScript("ut_script", "return true;"), &error), qPrintable(error));
    QCOMPARE(ScriptExtension::GetExtensionByName("ut_script"), script);
    QVERIFY(core.GetExtensions().contains(script));
    QVERIFY(core.GetCommandProcessor()->Exists("ut_command"));
    QCOMPARE(Scrollback::ScrollbackList.size(), windows + 1);

    // Another script with same name or path is refused and it doesn't affect the first one
    ScriptExtension *another = new ScriptExtension();
    QVERIFY(!another->LoadSrc("another.js", testScript("ut_script", "return true;"), &error));
    delete another;
    another = new ScriptExtension();
    QVERIFY(!another->LoadSrc("ut.js", testScript("another", "return true;"), &error));
    delete another;
    QVERIFY(ScriptExtension::GetExtensions().size() == 1);
    QCOMPARE(ScriptExtension::GetExtensionByPath("ut.js"), script);
    QTest::qWait(10);

    script->Unload();
    delete script;
    QVERIFY(ScriptExtension::GetExtensions().isEmpty());
    QVERIFY(core.GetExtensions().isEmpty());
    QVERIFY(!core.GetCommandProcessor()->Exists("ut_command"));
    QCOMPARE(Scrollback::ScrollbackList.size(), windows);
}

QTEST_GUILESS_MAIN(LibcoreTest)

#include "tst_libcoretest.moc"
