#include <QString>
#include <QCoreApplication>
#include <QtTest>
#include <QJSEngine>
#include <QJSValue>
#include "../../libcore/autocompletionengine.h"
#include "../../libcore/certificatetrust.h"
#include "../../libcore/exception.h"
#include "../../libcore/configuration.h"
#include "../../libcore/commandprocessor.h"
#include "../../libcore/core.h"
#include "../../libcore/generic.h"
#include "../../libcore/resources.h"
#include "../../libcore/scrollback.h"
#include "../../libcore/scripting/scriptextension.h"
#include "../../libcore/highlighter.h"
#include "../../libirc/libirc/serveraddress.h"
#include "../../libirc/libircclient/network.h"
#include "../../libcore/grumpyscript.h"
#include "../../libcore/grep.h"
#include "../../libirc/libircclient/user.h"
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
        void testCaseSplitMessage_data();
        void testCaseSplitMessage();
        void testCaseSplitMessageParts();
        void testCaseCommandNames();
        void testCaseConfigurationRemove();
        void testCaseScrollbackState();
        void testCaseAutocompletion_data();
        void testCaseAutocompletion();
        void testCaseGrep_data();
        void testCaseGrep();
        void testCaseBacklog();
        void testCaseScriptApi();
        void testCasePaths();
        void testCaseStripSpecial_data();
        void testCaseStripSpecial();
        void testCaseHighlighter_data();
        void testCaseHighlighter();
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

void LibcoreTest::testCaseSplitMessage_data()
{
    QTest::addColumn<QString>("text");
    const QString emoji = QString::fromUtf8("\xF0\x9F\x98\x80");
    // Woman + joiner + computer, this is displayed as 1 character
    const QString composed = QString::fromUtf8("\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB");
    QTest::newRow("one long word") << QString(1000, 'x');
    QTest::newRow("words") << QString("lorem ipsum dolor ").repeated(60).trimmed();
    QTest::newRow("czech words") << QString::fromUtf8("p\xC5\x99\xC3\xADli\xC5\xA1 \xC5\xBElu\xC5\xA5ou\xC4\x8Dk\xC3\xBD k\xC5\xAF\xC5\x88 ").repeated(60).trimmed();
    QTest::newRow("cyrillic without spaces") << QString::fromUtf8("\xD0\x96").repeated(500);
    QTest::newRow("emoji") << emoji.repeated(300);
    QTest::newRow("composed emoji") << composed.repeated(100);
    QTest::newRow("combining accents") << QString::fromUtf8("e\xCC\x81").repeated(400);
    QTest::newRow("too many accents") << "e" + QString::fromUtf8("\xCC\x81").repeated(400);
    QTest::newRow("short word and long word") << "a " + QString(400, 'x');
    QTest::newRow("long word and short word") << QString(400, 'x') + " a";
}

void LibcoreTest::testCaseSplitMessage()
{
    QFETCH(QString, text);
    // Different sizes, so that the text is split on every possible position
    for (int size = 40; size < 140; size++)
    {
        const QList<QString> messages = GrumpyIRC::CommandProcessor::SplitMessage(text, size, 20);
        int position = 0;
        QVERIFY(messages.size() > 1);
        foreach (const QString &message, messages)
        {
            QVERIFY(!message.isEmpty());
            QVERIFY(message.toUtf8().size() <= size);
            // Characters are not damaged
            QCOMPARE(QString::fromUtf8(message.toUtf8()), message);
            // Nothing is missing, except of the space between messages
            if (position > 0 && text.mid(position, message.size()) != message)
                QCOMPARE(text.at(position++), QChar(' '));
            QCOMPARE(text.mid(position, message.size()), message);
            position += static_cast<int>(message.size());
        }
        QCOMPARE(position, static_cast<int>(text.size()));
    }
}

void LibcoreTest::testCaseSplitMessageParts()
{
    using GrumpyIRC::CommandProcessor;
    typedef QList<QString> Parts;
    QCOMPARE(CommandProcessor::SplitMessage("", 40, 10), Parts());
    QCOMPARE(CommandProcessor::SplitMessage("hello world", 40, 10), Parts() << "hello world");
    QCOMPARE(CommandProcessor::SplitMessage(QString(40, 'x'), 40, 10), Parts() << QString(40, 'x'));
    // Words are not split
    QCOMPARE(CommandProcessor::SplitMessage(QString(30, 'a') + " " + QString(20, 'b'), 40, 10), Parts() << QString(30, 'a') << QString(20, 'b'));
    // Space right after the limit
    QCOMPARE(CommandProcessor::SplitMessage(QString(40, 'a') + " " + QString(20, 'b'), 40, 10), Parts() << QString(40, 'a') << QString(20, 'b'));
    // Only 1 space is removed
    QCOMPARE(CommandProcessor::SplitMessage(QString(30, 'a') + "  " + QString(20, 'b'), 40, 10), Parts() << QString(30, 'a') + " " << QString(20, 'b'));
    // Last message would be too short and there is no other space, this used to lose 1 character
    QCOMPARE(CommandProcessor::SplitMessage(QString(38, 'a') + " bcd", 40, 10), Parts() << QString(30, 'a') << QString(8, 'a') + " bcd");
    // Composed character is moved to next message as a whole
    const QString composed = QString::fromUtf8("\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x92\xBB");
    QCOMPARE(CommandProcessor::SplitMessage(QString(35, 'a') + composed + QString(20, 'b'), 40, 10), Parts() << QString(35, 'a') << composed + QString(20, 'b'));
}

static QString last_parameters;

static int testCommand(GrumpyIRC::SystemCommand *command, GrumpyIRC::CommandArgs args)
{
    Q_UNUSED(command);
    last_parameters = args.ParameterLine;
    return 0;
}

void LibcoreTest::testCaseCommandNames()
{
    using namespace GrumpyIRC;
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Core core;
    core.InitCfg(home.path());
    CommandProcessor *processor = core.GetCommandProcessor();
    processor->RegisterCommand(new SystemCommand("Ut.First", testCommand));
    QVERIFY(processor->Exists("ut.first"));
    QVERIFY(processor->Exists("UT.FIRST"));

    // Commands and parameters used by alias
    processor->RegisterAlias("MyAlias", "UT.first Some Text");
    processor->RegisterAlias("Second", "myALIAS");
    QVERIFY(processor->Exists("myalias"));
    foreach (const QString &command, QStringList() << "myalias" << "MyAlias" << "SECOND")
    {
        last_parameters.clear();
        QCOMPARE(processor->ProcessItem("/" + command + " And More", nullptr), 0);
        QCOMPARE(last_parameters, QString("Some Text And More"));
    }
    processor->UnregisterAlias("MYalias");
    QVERIFY(!processor->Exists("MyAlias"));
    QCOMPARE(processor->GetAList().size(), 1);

    // Script can't register a command which already exists, no matter of case, but it must not crash
    QString source = testScript("ut_script", "return !grumpy.register_cmd(\"UT.first\", \"f\") && !grumpy.register_cmd(\"SeconD\", \"f\") && "
                                             "grumpy.register_cmd(\"Ut.Own\", \"f\") && !grumpy.register_cmd(\"ut.OWN\", \"f\");");
    QString error;
    ScriptExtension *script = new ScriptExtension();
    QVERIFY2(script->LoadSrc("ut.js", source, &error), qPrintable(error));
    QVERIFY(processor->Exists("ut.own"));
    script->Unload();
    delete script;
    QVERIFY(!processor->Exists("ut.own"));
    QVERIFY(processor->Exists("ut.first"));
}

void LibcoreTest::testCaseConfigurationRemove()
{
    using GrumpyIRC::Configuration;
    QTemporaryDir home;
    QVERIFY(home.isValid());
    const QString file = home.path() + "/test.ini";
    Configuration first;
    first.SetAlternativeConfigFile(file);
    first.SetValue("keep", 1);
    first.SetValue("remove", 2);
    first.SetValue("restore", 3);
    first.Extension_SetValue("script", "keep", 4);
    first.Extension_SetValue("script", "remove", 5);
    first.Save();

    // Another instance that is using the same file
    Configuration second;
    second.SetAlternativeConfigFile(file);
    second.Load();
    second.SetValue("another", 6);
    second.Save();

    first.RemoveValue("remove");
    first.RemoveValue("unknown");
    first.RemoveValue("restore");
    first.SetValue("restore", 7);
    first.Extension_RemoveValue("script", "remove");
    first.Save();

    Configuration loaded;
    loaded.SetAlternativeConfigFile(file);
    loaded.Load();
    QVERIFY(!loaded.Contains("remove"));
    QVERIFY(!loaded.Extension_Contains("script", "remove"));
    QCOMPARE(loaded.GetValueAsInt("keep"), 1);
    QCOMPARE(loaded.GetValueAsInt("restore"), 7);
    QCOMPARE(loaded.Extension_GetValueAsInt("script", "keep"), 4);
    // Options of the other instance are preserved
    QCOMPARE(loaded.GetValueAsInt("another"), 6);
}

void LibcoreTest::testCaseScrollbackState()
{
    using namespace GrumpyIRC;
    Scrollback scrollback(ScrollbackType_Channel);
    QSignalSpy modified(&scrollback, SIGNAL(Event_StateModified()));
    QHash<QString, QVariant> hash;

    // Everyone needs to know about the new state
    hash.insert("scrollbackState", static_cast<int>(ScrollbackState_UnreadMessages));
    scrollback.LoadHash(hash);
    QCOMPARE(scrollback.GetState(), ScrollbackState_UnreadMessages);
    QCOMPARE(modified.count(), 1);
    scrollback.LoadHash(hash);
    scrollback.LoadHash(QHash<QString, QVariant>());
    QCOMPARE(scrollback.GetState(), ScrollbackState_UnreadMessages);
    QCOMPARE(modified.count(), 1);

    // Highlight is not lost
    scrollback.SetState(ScrollbackState_UnreadNotice);
    scrollback.LoadHash(hash);
    QCOMPARE(scrollback.GetState(), ScrollbackState_UnreadNotice);
    QCOMPARE(modified.count(), 2);

    // Window was read by another client
    hash.insert("scrollbackState", static_cast<int>(ScrollbackState_Normal));
    scrollback.LoadHash(hash);
    QCOMPARE(scrollback.GetState(), ScrollbackState_Normal);
    QCOMPARE(modified.count(), 3);

    // Window which is being displayed is always read
    scrollback.IgnoreState = true;
    hash.insert("scrollbackState", static_cast<int>(ScrollbackState_UnreadMessages));
    scrollback.LoadHash(hash);
    QCOMPARE(scrollback.GetState(), ScrollbackState_Normal);
    QCOMPARE(modified.count(), 3);
}

void LibcoreTest::testCaseAutocompletion_data()
{
    // Pipe stands for cursor
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("output");
    QTest::newRow("empty") << "|" << "";
    QTest::newRow("nick") << "ali|" << "alice: |";
    QTest::newRow("nick, cursor inside") << "a|li" << "alice: |";
    QTest::newRow("nick, cursor on start") << "|ali" << "alice: |";
    QTest::newRow("nick before other word") << "ali| how are you" << "alice: |how are you";
    QTest::newRow("nick before other word, cursor inside") << "al|i how are you" << "alice: |how are you";
    QTest::newRow("nick inside of sentence") << "hello ali| how are you" << "hello alice| how are you";
    QTest::newRow("nick inside of sentence, cursor inside") << "hello a|li how are you" << "hello alice| how are you";
    QTest::newRow("nick on end of sentence") << "hello ali|" << "hello alice|";
    QTest::newRow("one letter") << "b| x" << "bob: |x";
    QTest::newRow("last letter") << "hello b|" << "hello bob|";
    QTest::newRow("after space") << "ali |" << "";
    QTest::newRow("between spaces") << "ali | bob" << "";
    QTest::newRow("before word") << "hello |ali" << "hello alice|";
    QTest::newRow("more nicks") << "hello ca| x" << "hello carl| x";
    QTest::newRow("unknown") << "hello xyz| ali" << "";
    QTest::newRow("czech") << QString::fromUtf8("\xC5\xBElu\xC5\xA5 \xC5\xBE" "a| x") << QString::fromUtf8("\xC5\xBElu\xC5\xA5 \xC5\xBE" "aneta| x");
    QTest::newRow("channel") << "/join #gr|" << "/join #grumpy|";
    QTest::newRow("channel, cursor inside") << "see #g|r now" << "see #grumpy| now";
    QTest::newRow("command") << "/jo|" << "/join |";
    QTest::newRow("command, cursor inside") << "/j|o #grumpy" << "/join |#grumpy";
    QTest::newRow("command inside of sentence") << "hello /jo|" << "";
}

void LibcoreTest::testCaseAutocompletion()
{
    using namespace GrumpyIRC;
    QFETCH(QString, input);
    QFETCH(QString, output);
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Core core;
    core.InitCfg(home.path());
    AutocompletionEngine engine;
    AutocompletionInformation information;
    information.Position = static_cast<int>(input.indexOf('|'));
    information.FullText = QString(input).remove('|');
    const QList<QString> users = QList<QString>() << "alice" << "bob" << "carl" << "carla" << QString::fromUtf8("\xC5\xBE" "aneta");
    AutocompletionInformation result = engine.Execute(information, QList<QString>() << "join" << "part", users, QList<QString>() << "#grumpy" << "#other");
    QCOMPARE(result.Success, !output.isEmpty());
    if (result.Success)
        result.FullText.insert(result.Position, '|');
    QCOMPARE(result.FullText, output);
}

void LibcoreTest::testCaseHighlighter_data()
{
    QTest::addColumn<QString>("definition");
    QTest::addColumn<bool>("regex");
    QTest::addColumn<bool>("case_sensitive");
    QTest::addColumn<int>("type");
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("result");
    const int message = GrumpyIRC::ScrollbackItemType_Message;
    QTest::newRow("message") << "word" << false << false << message << "some WORD here" << true;
    QTest::newRow("no match") << "word" << false << false << message << "something else" << false;
    QTest::newRow("case") << "word" << false << true << message << "some WORD here" << false;
    QTest::newRow("notice") << "word" << false << false << static_cast<int>(GrumpyIRC::ScrollbackItemType_Notice) << "word" << true;
    QTest::newRow("action") << "word" << false << false << static_cast<int>(GrumpyIRC::ScrollbackItemType_Act) << "word" << true;
    QTest::newRow("join") << "word" << false << false << static_cast<int>(GrumpyIRC::ScrollbackItemType_Join) << "word" << false;
    QTest::newRow("empty") << "" << false << false << message << "text" << false;
    QTest::newRow("empty regex") << "" << true << false << message << "text" << false;
    QTest::newRow("nick") << "$nick" << false << false << message << "hi ME[X]: hello" << true;
    QTest::newRow("nick, no match") << "$nick" << false << false << message << "hi mex: hello" << false;
    QTest::newRow("regex") << "w.rd$" << true << false << message << "some WORD" << true;
    QTest::newRow("regex, case") << "w.rd$" << true << true << message << "some WORD" << false;
    QTest::newRow("regex, nick") << "^$nick[:,]" << true << false << message << "me[x]: hello" << true;
    QTest::newRow("regex, nick, no match") << "^$nick[:,]" << true << false << message << "mex: hello" << false;
}

void LibcoreTest::testCaseHighlighter()
{
    using namespace GrumpyIRC;
    QFETCH(QString, definition);
    QFETCH(bool, regex);
    QFETCH(bool, case_sensitive);
    QFETCH(int, type);
    QFETCH(QString, text);
    QFETCH(bool, result);
    libirc::ServerAddress server("irc.example.org", false, 6667, "me[x]");
    libircclient::Network network(server, "example");
    ScrollbackItem item(text, static_cast<ScrollbackItemType>(type));
    Highlighter highlighter(definition);
    highlighter.IsRegex = regex;
    // Options can be changed anytime
    highlighter.CaseSensitive = !case_sensitive;
    highlighter.IsMatching(&item, &network);
    highlighter.CaseSensitive = case_sensitive;
    QCOMPARE(highlighter.IsMatching(&item, &network), result);
}

void LibcoreTest::testCaseStripSpecial_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("output");
    QTest::newRow("empty") << "" << "";
    QTest::newRow("plain") << QString::fromUtf8("P\xC5\x99\xC3\xADli\xC5\xA1, 1,2") << QString::fromUtf8("P\xC5\x99\xC3\xADli\xC5\xA1, 1,2");
    QTest::newRow("all formats") << "\x02" "b\x1d" "i\x1f" "u\x1e" "s\x11" "m\x16" "r\x0f" "x" << "biusmrx";
    QTest::newRow("color") << "\x03" "4red\x03 text" << "red text";
    QTest::newRow("two digits") << "\x03" "04red" << "red";
    QTest::newRow("three digits") << "\x03" "123" << "3";
    QTest::newRow("background") << "\x03" "4,12red\x03" "1,2x" << "redx";
    QTest::newRow("comma is text") << "\x03" "4,red" << ",red";
    QTest::newRow("comma without color") << "\x03,4" << ",4";
    QTest::newRow("on the end") << "text\x03" << "text";
    QTest::newRow("number on the end") << "text\x03" "4" << "text";
    QTest::newRow("comma on the end") << "text\x03" "4," << "text,";
    QTest::newRow("background on the end") << "text\x03" "4,5" << "text";
    QTest::newRow("hex") << "\x04" "ff00AAred\x04" "ff0000,00ff00x\x04" << "redx";
    QTest::newRow("incomplete hex") << "\x04" "ff00x" << "ff00x";
}

void LibcoreTest::testCaseStripSpecial()
{
    QFETCH(QString, input);
    QFETCH(QString, output);
    QCOMPARE(GrumpyIRC::Generic::StripSpecial(input), output);
}

void LibcoreTest::testCasePaths()
{
    using namespace GrumpyIRC;
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Core core;
    core.InitCfg(home.path());
    Configuration *configuration = core.GetConfiguration();
    QCOMPARE(QDir::cleanPath(configuration->GetHomeScriptPath()), home.path() + "/scripts");
    QCOMPARE(QDir::cleanPath(configuration->GetHomeExtensionPath()), home.path() + "/extensions");
    QCOMPARE(QDir::cleanPath(GrumpyScript::ReplaceStdVars("$grumpy.paths.home/x")), home.path() + "/x");
    QCOMPARE(QDir::cleanPath(GrumpyScript::ReplaceStdVars("$grumpy.paths.home.script/x.js")), home.path() + "/scripts/x.js");
    QCOMPARE(QDir::cleanPath(GrumpyScript::ReplaceStdVars("$grumpy.paths.home.extension/x.js")), home.path() + "/extensions/x.js");
    QCOMPARE(QDir::cleanPath(GrumpyScript::ReplaceStdVars("$grumpy.paths.script")), QCoreApplication::applicationDirPath() + "/scripts");
}

void LibcoreTest::testCaseScriptApi()
{
    using namespace GrumpyIRC;
    QTemporaryDir home;
    QVERIFY(home.isValid());
    Core core;
    core.InitCfg(home.path());
    QString error;
    ScriptExtension *script = new ScriptExtension();
    QVERIFY2(script->LoadSrc("ut.js", testScript("ut_script", "return true;"), &error), qPrintable(error));
    QJSEngine *engine = script->GetEngine();
    auto js = [engine](const QString &code) { return engine->evaluate(code).toString(); };

    QCOMPARE(js("grumpy.get_version().String"), Configuration::GetVersion());
    QCOMPARE(js("var v = grumpy.get_version(); [v.Major, v.Minor, v.Revision].join('.')"), Configuration::GetVersion());

    QCOMPARE(js("typeof grumpy.get_cfg('missing')"), QString("undefined"));
    QCOMPARE(js("grumpy.get_cfg('missing', 20) + 1"), QString("21"));
    QCOMPARE(js("grumpy.get_cfg('missing', [1, 2]).length"), QString("2"));
    QCOMPARE(js("grumpy.set_cfg('number', 5); grumpy.get_cfg('number', 20) + 1"), QString("6"));
    QCOMPARE(js("grumpy.set_cfg('empty', ''); '<' + grumpy.get_cfg('empty', 'default') + '>'"), QString("<>"));
    QCOMPARE(js("grumpy.set_cfg('no', false); grumpy.get_cfg('no', true)"), QString("false"));
    QCOMPARE(js("grumpy.set_cfg('list', ['a', 'b']); grumpy.get_cfg('list', []).join('-')"), QString("a-b"));

    // Every function that is described in help must exist
    foreach (const QString &function, script->GetFunctions())
        QVERIFY2(js("typeof " + function) == "function", qPrintable(function));
    delete script;
}

void LibcoreTest::testCaseBacklog()
{
    using namespace GrumpyIRC;
    auto ids = [](const QList<QVariant> &items)
    {
        QStringList result;
        foreach (const QVariant &item, items)
            result << QString::number(item.toHash()["_id"].toUInt());
        return result.join(" ");
    };
    Scrollback scrollback;
    for (int i = 0; i < 10; i++)
        scrollback.InsertText(QString::number(i));
    QCOMPARE(ids(scrollback.FetchBacklog(5, 2)), QString("3 4"));
    QCOMPARE(ids(scrollback.FetchBacklog(3, 100)), QString("0 1 2"));
    QCOMPARE(ids(scrollback.FetchBacklog(3, 3)), QString("0 1 2"));
    QCOMPARE(ids(scrollback.FetchBacklog(0, 10)), QString());
    QCOMPARE(ids(scrollback.FetchBacklog(10, 2)), QString("8 9"));
    QCOMPARE(ids(scrollback.FetchBacklog(50, 2)), QString());
    // Old items are not available anymore
    scrollback.Resize(4);
    QCOMPARE(ids(scrollback.FetchBacklog(8, 100)), QString("6 7"));
    QCOMPARE(ids(scrollback.FetchBacklog(2, 2)), QString());
    QCOMPARE(scrollback.GetSITotalCount(), static_cast<scrollback_id_t>(10));

    Scrollback client;
    client.InsertText("5");
    client.PrependItems(QList<ScrollbackItem>() << ScrollbackItem("3") << ScrollbackItem("4"));
    QCOMPARE(client.GetSICount(), 3);
    QCOMPARE(client.GetItems().first().GetText(), QString("3"));
    QCOMPARE(client.GetItems().last().GetText(), QString("5"));
    QCOMPARE(client.GetSITotalCount(), static_cast<scrollback_id_t>(3));
}

void LibcoreTest::testCaseGrep_data()
{
    // Highlighted text is between < and >
    QTest::addColumn<QString>("regex");
    QTest::addColumn<bool>("match_nick");
    QTest::addColumn<QString>("output");
    QTest::newRow("word") << "text" << false << "this is a <text> 4 you";
    QTest::newRow("more matches") << "is" << false << "th<is> <is> a text 4 you";
    QTest::newRow("group") << "(te)xt" << false << "this is a <text> 4 you";
    QTest::newRow("empty group") << "text(x*)" << false << "this is a <text> 4 you";
    QTest::newRow("unused group") << "(nothing)|text" << false << "this is a <text> 4 you";
    QTest::newRow("number") << "4" << false << "this is a text <4> you";
    QTest::newRow("empty match") << "x*" << false << "this is a te<x>t 4 you";
    QTest::newRow("start and end") << "^t|u$" << false << "<t>his is a text 4 yo<u>";
    QTest::newRow("no match") << "bob" << false << "";
    QTest::newRow("nick") << "bob" << true << "this is a text 4 you";
}

void LibcoreTest::testCaseGrep()
{
    using namespace GrumpyIRC;
    QFETCH(QString, regex);
    QFETCH(bool, match_nick);
    QFETCH(QString, output);
    libircclient::User user;
    user.SetNick("bob");
    GREP grep(regex);
    grep.MatchNick = match_nick;
    const QList<ScrollbackItem> result = grep.Exec(QList<ScrollbackItem>() << ScrollbackItem("this is a text 4 you", ScrollbackItemType_Message, user));
    QCOMPARE(static_cast<int>(result.size()), output.isEmpty() ? 0 : 1);
    if (output.isEmpty())
        return;
    output.replace("<", "\x03" "04\x02").replace(">", "\x03\x02");
    QCOMPARE(result.first().GetText(), output);
}

QTEST_GUILESS_MAIN(LibcoreTest)

#include "tst_libcoretest.moc"
