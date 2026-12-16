#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// Svaki korisnik ima dva odvojena racuna: dinarski (RSD) i devizni (EUR).
// Novac se NE preracunava iz jedne valute u drugu.
enum class Valuta { RSD, EUR };

// Jedna transakcija u istoriji racuna
struct Transakcija {
    QDateTime vreme;         // kada se desila
    QString vrsta;           // "Podizanje" ili "Uplata"
    long long iznos;         // + za uplatu, - za podizanje (u valuti racuna)
    long long stanjePosle;   // stanje tog racuna posle transakcije
    Valuta valuta = Valuta::RSD;   // na kom racunu se desila
};

// Jedan korisnik banke sa svoja dva racuna
struct Nalog {
    QString ime;
    QString prezime;
    QString pin;             // 4 cifre, jedinstven: po njemu se korisnik prijavljuje
    QString jmbg;            // 13 cifara
    QString ulica;
    QString brojUlice;
    long long stanjeRsd = 0; // stanje dinarskog racuna
    long long stanjeEur = 0; // stanje deviznog racuna
    QList<Transakcija> transakcije;   // obe valute, od najstarije ka najnovijoj
};

QString saTackama(long long iznos);                  // 12500 -> "12.500"
QString oznaka(Valuta valuta);                       // "RSD" ili "EUR"
QString uValuti(long long iznos, Valuta valuta);     // (12500, RSD) -> "12.500 RSD"

// LOGIKA bankomata: ovde nema nicega sto se vidi na ekranu.
// Cuva sve naloge u fajlu (JSON), pa se oni pamte i kad se program zatvori.
// Posle prijave, stanje/podizanje/uplata/istorija se odnose na prijavljenog korisnika.
class Bankomat {
public:
    static constexpr int MAKS_POKUSAJA = 3;   // posle ovoliko pogresnih PIN-ova pristup se blokira

    explicit Bankomat(const QString& putanjaFajla);   // ucitava naloge iz fajla (ako postoji)

    // Rezultat jedne provere PIN-a pri prijavi
    enum class Provera {
        Ispravan,      // postoji nalog sa ovim PIN-om -> korisnik je prijavljen
        Pogresan,      // nema takvog PIN-a, ali ima jos pokusaja
        Blokiran,      // nema takvog PIN-a i ovo je bio poslednji pokusaj
        NeispravanUnos // nije uneto tacno 4 cifre (ovo se NE racuna kao pokusaj)
    };

    // Rezultat pravljenja novog naloga
    enum class Registracija {
        Uspeh,
        PraznoPolje,      // neko polje nije popunjeno
        NeispravnoIme,    // ime ili prezime sadrzi nesto osim slova (dozvoljeni su razmak i crtica)
        NeispravanPin,    // PIN nije tacno 4 cifre
        NeispravanJmbg,   // JMBG nije tacno 13 cifara
        PinPostoji,       // vec postoji nalog sa ovim PIN-om
        JmbgPostoji       // vec postoji nalog sa ovim JMBG-om (jedna osoba = jedan nalog)
    };

    // Rezultat podizanja ili uplate
    enum class Transfer {
        Uspeh,
        NeispravanIznos,      // iznos je 0 ili manji
        NedovoljnoSredstava   // podizanje veceg iznosa nego sto ima na racunu
    };

    // --- Nalozi ---
    Registracija kreirajNalog(Nalog novi);
    bool pinPostoji(const QString& pin) const;
    bool jmbgPostoji(const QString& jmbg) const;
    static bool jeIme(const QString& tekst);   // samo slova (i razmak/crtica izmedju reci)?
    int brojNaloga() const { return nalozi.size(); }

    // --- Prijava ---
    Provera proveriPin(const QString& unos);   // ako je ispravan, korisnik postaje prijavljen
    int preostaloPokusaja() const { return MAKS_POKUSAJA - pogresnih; }
    void odjavi() { aktivni = -1; }
    const Nalog& korisnik() const { return nalozi[aktivni]; }   // samo dok je neko prijavljen

    // --- PIN prijavljenog korisnika ---
    static bool jeFormatPina(const QString& unos);   // tacno 4 cifre?
    bool jeIspravanPin(const QString& unos) const { return unos == korisnik().pin; }
    bool promeniPin(const QString& stari, const QString& novi);

    // --- Novac prijavljenog korisnika (svaka valuta ima svoj racun) ---
    long long stanje(Valuta valuta) const;
    Transfer podigni(long long iznos, Valuta valuta);
    Transfer uplati(long long iznos, Valuta valuta);
    QList<Transakcija> istorija(Valuta valuta) const;   // samo transakcije tog racuna

private:
    static bool samoCifre(const QString& tekst, int duzina);
    long long& stanjeRacuna(Valuta valuta);   // za menjanje stanja izabranog racuna
    void zapisi(const QString& vrsta, long long iznos, Valuta valuta);   // dodaje transakciju i cuva fajl
    void ucitaj();
    void sacuvaj() const;

    QString putanja;          // fajl sa nalozima
    QList<Nalog> nalozi;      // svi korisnici
    int aktivni = -1;         // indeks prijavljenog korisnika u "nalozi" (-1 = niko)
    int pogresnih = 0;        // koliko puta je zaredom unet pogresan PIN
};
