#include <QDomDocument>
#include <QtTest>

#include "news/NewsEntry.h"

class NewsEntryTest : public QObject {
    Q_OBJECT

   private slots:
    void parsesAtomLink();
    void fallsBackToEntryId();
};

void NewsEntryTest::parsesAtomLink()
{
    QDomDocument document;
    QVERIFY(document.setContent(
        "<entry xmlns=\"http://www.w3.org/2005/Atom\">"
        "<id>tag:github.com,2008:Grit::Commit/example</id>"
        "<link rel=\"alternate\" type=\"text/html\" href=\"https://github.com/valvicthe/Vireo/commit/example\"/>"
        "<title>\n        Latest push\n    </title><content>Commit details</content>"
        "</entry>"));

    NewsEntry entry;
    QVERIFY(NewsEntry::fromXmlElement(document.documentElement(), &entry));
    QCOMPARE(entry.title, "Latest push");
    QCOMPARE(entry.link, "https://github.com/valvicthe/Vireo/commit/example");
}

void NewsEntryTest::fallsBackToEntryId()
{
    QDomDocument document;
    QVERIFY(document.setContent("<entry><id>https://example.com/news/1</id><title>News</title></entry>"));

    NewsEntry entry;
    QVERIFY(NewsEntry::fromXmlElement(document.documentElement(), &entry));
    QCOMPARE(entry.link, "https://example.com/news/1");
}

QTEST_GUILESS_MAIN(NewsEntryTest)
#include "NewsEntry_test.moc"
