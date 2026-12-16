#include "bankomat.h"

#include <cstdlib>          // std::llabs
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>        // upisuje fajl "sve ili nista", da se ne pokvari ako program pukne

QString saTackama(long long iznos) {
    QString cifre = QString::number(std::llabs(iznos));
    for (int i = cifre.size() - 3; i > 0; i -= 3) {   // tacka posle svake 3 cifre, s desna
        cifre.insert(i, '.');
    }
    return iznos < 0 ? "-" + cifre : cifre;
}

QString oznaka(Valuta valuta) {
    return valuta == Valuta::EUR ? "EUR" : "RSD";
}

QString uValuti(long long iznos, Valuta valuta) {
    return saTackama(iznos) + " " + oznaka(valuta);
}

Bankomat::Bankomat(const QString& putanjaFajla) : putanja(putanjaFajla) {
    ucitaj();
}

bool Bankomat::samoCifre(const QString& tekst, int duzina) {
    if (tekst.size() != duzina) return false;
    for (QChar c : tekst) {
        if (!c.isDigit()) return false;
    }
    return true;
}

bool Bankomat::jeFormatPina(const QString& unos) {
    return samoCifre(unos, 4);
}

// ---------------- Nalozi ----------------

bool Bankomat::pinPostoji(const QString& pin) const {
    for (const Nalog& n : nalozi) {
        if (n.pin == pin) return true;
    }
    return false;
}

bool Bankomat::jmbgPostoji(const QString& jmbg) const {
    for (const Nalog& n : nalozi) {
        if (n.jmbg == jmbg) return true;
    }
    return false;
}

// "Marko", "Ana Marija", "Jovanović-Petrović" su ispravni; "Marko1", "-", "M@rko" nisu
bool Bankomat::jeIme(const QString& tekst) {
    if (tekst.isEmpty() || !tekst.front().isLetter() || !tekst.back().isLetter()) return false;
    for (QChar c : tekst) {
        if (!c.isLetter() && c != ' ' && c != '-') return false;   // isLetter prima i č, ć, š, đ, ž
    }
    return true;
}

Bankomat::Registracija Bankomat::kreirajNalog(Nalog novi) {
    novi.ime = novi.ime.trimmed();   // bez razmaka na pocetku i kraju
    novi.prezime = novi.prezime.trimmed();
    novi.ulica = novi.ulica.trimmed();
    novi.brojUlice = novi.brojUlice.trimmed();

    if (novi.ime.isEmpty() || novi.prezime.isEmpty() || novi.pin.isEmpty() || novi.jmbg.isEmpty() ||
        novi.ulica.isEmpty() || novi.brojUlice.isEmpty()) {
        return Registracija::PraznoPolje;
    }
    if (!jeIme(novi.ime) || !jeIme(novi.prezime)) return Registracija::NeispravnoIme;
    if (!jeFormatPina(novi.pin)) return Registracija::NeispravanPin;
    if (!samoCifre(novi.jmbg, 13)) return Registracija::NeispravanJmbg;
    if (pinPostoji(novi.pin)) return Registracija::PinPostoji;
    if (jmbgPostoji(novi.jmbg)) return Registracija::JmbgPostoji;

    novi.stanjeRsd = 0;   // oba nova racuna su prazna
    novi.stanjeEur = 0;
    novi.transakcije.clear();
    nalozi.append(novi);
    sacuvaj();
    return Registracija::Uspeh;
}

// ---------------- Prijava i PIN ----------------

Bankomat::Provera Bankomat::proveriPin(const QString& unos) {
    if (!jeFormatPina(unos)) return Provera::NeispravanUnos;

    for (int i = 0; i < nalozi.size(); ++i) {
        if (nalozi[i].pin == unos) {
            aktivni = i;     // ovaj korisnik je sada prijavljen
            pogresnih = 0;   // uspesna prijava brise prethodne greske
            return Provera::Ispravan;
        }
    }

    ++pogresnih;
    return pogresnih >= MAKS_POKUSAJA ? Provera::Blokiran : Provera::Pogresan;
}

bool Bankomat::promeniPin(const QString& stari, const QString& novi) {
    if (!jeIspravanPin(stari) || !jeFormatPina(novi) || pinPostoji(novi)) return false;
    nalozi[aktivni].pin = novi;
    sacuvaj();
    return true;
}

// ---------------- Novac ----------------

long long Bankomat::stanje(Valuta valuta) const {
    return valuta == Valuta::EUR ? korisnik().stanjeEur : korisnik().stanjeRsd;
}

long long& Bankomat::stanjeRacuna(Valuta valuta) {
    Nalog& n = nalozi[aktivni];
    return valuta == Valuta::EUR ? n.stanjeEur : n.stanjeRsd;
}

Bankomat::Transfer Bankomat::podigni(long long iznos, Valuta valuta) {
    if (iznos <= 0) return Transfer::NeispravanIznos;
    if (iznos > stanje(valuta)) return Transfer::NedovoljnoSredstava;
    stanjeRacuna(valuta) -= iznos;
    zapisi("Podizanje", -iznos, valuta);
    return Transfer::Uspeh;
}

Bankomat::Transfer Bankomat::uplati(long long iznos, Valuta valuta) {
    if (iznos <= 0) return Transfer::NeispravanIznos;
    stanjeRacuna(valuta) += iznos;
    zapisi("Uplata", iznos, valuta);
    return Transfer::Uspeh;
}

QList<Transakcija> Bankomat::istorija(Valuta valuta) const {
    QList<Transakcija> lista;
    for (const Transakcija& t : korisnik().transakcije) {
        if (t.valuta == valuta) lista.append(t);
    }
    return lista;
}

void Bankomat::zapisi(const QString& vrsta, long long iznos, Valuta valuta) {
    nalozi[aktivni].transakcije.append({QDateTime::currentDateTime(), vrsta, iznos, stanje(valuta), valuta});
    sacuvaj();
}

// ---------------- Fajl (JSON) ----------------
// Izgled fajla:
// { "nalozi": [ { "ime": "Marko", "prezime": "...", "pin": "1234", ...,
//                 "stanjeRsd": 5000, "stanjeEur": 100,
//                 "transakcije": [ { "vreme": "2026-12-13T22:40:00", "vrsta": "Uplata",
//                                    "iznos": 100, "stanjePosle": 100, "valuta": "EUR" } ] } ] }

void Bankomat::ucitaj() {
    QFile fajl(putanja);
    if (!fajl.open(QIODevice::ReadOnly)) return;   // fajl jos ne postoji: nema naloga

    const QJsonArray niz = QJsonDocument::fromJson(fajl.readAll()).object()["nalozi"].toArray();
    for (const QJsonValue& v : niz) {
        const QJsonObject o = v.toObject();
        Nalog n;
        n.ime = o["ime"].toString();
        n.prezime = o["prezime"].toString();
        n.pin = o["pin"].toString();
        n.jmbg = o["jmbg"].toString();
        n.ulica = o["ulica"].toString();
        n.brojUlice = o["brojUlice"].toString();
        // Stariji fajlovi imaju samo "stanje" (dinari) i nemaju devizni racun -> 0 EUR
        n.stanjeRsd = o.contains("stanjeRsd") ? o["stanjeRsd"].toInteger() : o["stanje"].toInteger();
        n.stanjeEur = o["stanjeEur"].toInteger();
        for (const QJsonValue& tv : o["transakcije"].toArray()) {
            const QJsonObject t = tv.toObject();
            QString vrsta = t["vrsta"].toString();
            // Prethodna verzija je evre preracunavala u dinare i skidala ih sa dinarskog racuna.
            // Takva transakcija ostaje na RSD racunu, a u opisu pise koliko je evra bilo.
            if (t["eur"].toInteger() > 0) vrsta += QString(" (%1 EUR)").arg(saTackama(t["eur"].toInteger()));
            n.transakcije.append({QDateTime::fromString(t["vreme"].toString(), Qt::ISODate),
                                  vrsta, t["iznos"].toInteger(), t["stanjePosle"].toInteger(),
                                  t["valuta"].toString() == "EUR" ? Valuta::EUR : Valuta::RSD});   // bez "valuta" -> RSD
        }
        nalozi.append(n);
    }
}

void Bankomat::sacuvaj() const {
    QJsonArray niz;
    for (const Nalog& n : nalozi) {
        QJsonArray transakcije;
        for (const Transakcija& t : n.transakcije) {
            transakcije.append(QJsonObject{
                {"vreme", t.vreme.toString(Qt::ISODate)},
                {"vrsta", t.vrsta},
                {"iznos", t.iznos},
                {"stanjePosle", t.stanjePosle},
                {"valuta", oznaka(t.valuta)},
            });
        }
        niz.append(QJsonObject{
            {"ime", n.ime},
            {"prezime", n.prezime},
            {"pin", n.pin},
            {"jmbg", n.jmbg},
            {"ulica", n.ulica},
            {"brojUlice", n.brojUlice},
            {"stanjeRsd", n.stanjeRsd},
            {"stanjeEur", n.stanjeEur},
            {"transakcije", transakcije},
        });
    }

    QSaveFile fajl(putanja);
    if (!fajl.open(QIODevice::WriteOnly)) return;
    fajl.write(QJsonDocument(QJsonObject{{"nalozi", niz}}).toJson());
    fajl.commit();
}
