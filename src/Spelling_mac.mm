/**
 * @file Spelling_mac.mm
 * @brief MacOS spell checking with NSSpellChecker (the checker TextEdit and Mail use).
 */
#include "Spelling.h"

#import <AppKit/AppKit.h>

namespace SpellBackend {

bool available()
{
    return true;   // the shared checker is created on first use
}

QStringList languages()
{
    QStringList out;
    @autoreleasepool {
        for (NSString *lang in [[NSSpellChecker sharedSpellChecker] availableLanguages])
            out << QString::fromNSString(lang);
    }
    return out;
}

bool check(const QString &word, const QString &language)
{
    @autoreleasepool {
        NSSpellChecker *checker = [NSSpellChecker sharedSpellChecker];
        NSString *w = word.toNSString();
        NSString *lang = language.isEmpty() ? nil : language.toNSString();
        const NSRange r = [checker checkSpellingOfString:w
                                              startingAt:0
                                                language:lang
                                                    wrap:NO
                                  inSpellDocumentWithTag:0
                                               wordCount:nullptr];
        return r.location == NSNotFound;
    }
}

QStringList guesses(const QString &word, const QString &language)
{
    QStringList out;
    @autoreleasepool {
        NSSpellChecker *checker = [NSSpellChecker sharedSpellChecker];
        NSString *w = word.toNSString();
        NSString *lang = language.isEmpty() ? nil : language.toNSString();
        NSArray<NSString *> *g = [checker guessesForWordRange:NSMakeRange(0, [w length])
                                                     inString:w
                                                     language:lang
                                       inSpellDocumentWithTag:0];
        for (NSString *s in g) out << QString::fromNSString(s);
    }
    return out;
}

void learn(const QString &word)
{
    @autoreleasepool {
        [[NSSpellChecker sharedSpellChecker] learnWord:word.toNSString()];
    }
}

} // namespace SpellBackend
