#include <QString>
#include <QCoreApplication>
#include <QtTest>
#include <QJSEngine>
#include <QJSValue>
#include "../../libcore/certificatetrust.h"
#include "../../libcore/exception.h"
#include "../../libcore/configuration.h"
#include "../../libcore/commandprocessor.h"
#include "../../libcore/generic.h"
#include "../../libcore/resources.h"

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

QTEST_GUILESS_MAIN(LibcoreTest)

#include "tst_libcoretest.moc"
