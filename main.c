#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_OPERATIONS 100

typedef struct {
    int jour;
    int mois;
    int annee;
} Date;

typedef enum {
    INITIAL = 0,
    DEPOT = 1,
    RETRAIT = 2,
    CLOTURE = 3
} TypeOperation;

typedef struct {
    char libelle[32];
    Date dateOp;
    Date dateVal;           /* DEPOT/INITIAL: dateOp + joursBanque | RETRAIT: dateOp - joursBanque */
    TypeOperation type;
    double debit;           /* Montant retire (D) */
    double credit;          /* Montant depose (C) */
    double soldeApres;      /* Solde crediteur SC apres l'operation */
    int nbJours;            /* NjC = Dv(suivante) - Dv(actuelle), dernier jour exclu */
    double interetPeriode;  /* IC = (SC * TxC * NjC) / (100 * baseJours) */
} Operation;

typedef struct {
    Date dateOuverture;
    double soldeInitial;
    double soldeCourant;
    double tauxAnnuel;       /* TxC en pourcentage (ex: 2.25) */
    int baseJours;           /* 360 ou 365 */
    int joursBanque;        /* Decalage de valeur en jours (ex: 7) */
    double interetsCumules;
    Operation ops[MAX_OPERATIONS];
    int nbOps;
} CompteEpargne;

/* Verifie si une annee est bissextile */
int estBissextile(int annee) {
    return ((annee % 4 == 0 && annee % 100 != 0) || (annee % 400 == 0));
}

/* Nombre de jours dans un mois donne */
int joursDansMois(int mois, int annee) {
    switch (mois) {
        case 1: case 3: case 5: case 7: case 8: case 10: case 12:
            return 31;
        case 4: case 6: case 9: case 11:
            return 30;
        case 2:
            return estBissextile(annee) ? 29 : 28;
        default:
            return 30;
    }
}

/* Validation basique d'une date */
int dateValide(Date d) {
    if (d.annee < 1900 || d.mois < 1 || d.mois > 12) {
        return 0;
    }
    int maxJ = joursDansMois(d.mois, d.annee);
    return (d.jour >= 1 && d.jour <= maxJ);
}

/* Convertit une date en numero de jour julien */
long dateEnJoursJuliens(Date d) {
    long y = d.annee;
    long m = d.mois;
    long day = d.jour;

    return (1461L * (y + 4800L + (m - 14L) / 12L)) / 4L +
           (367L * (m - 2L - 12L * ((m - 14L) / 12L))) / 12L -
           (3L * ((y + 4900L + (m - 14L) / 12L) / 100L)) / 4L +
           day - 32075L;
}

/* Reconvertit un numero de jour julien en Date (JJ/MM/AAAA) */
Date joursJuliensEnDate(long jdn) {
    long l = jdn + 68569L;
    long n = (4L * l) / 146097L;
    l = l - (146097L * n + 3L) / 4L;
    long i = (4000L * (l + 1L)) / 1461001L;
    l = l - (1461L * i) / 4L + 31L;
    long j = (80L * l) / 2447L;
    int jour = (int)(l - (2447L * j) / 80L);
    l = j / 11L;
    int mois = (int)(j + 2L - 12L * l);
    int annee = (int)(100L * (n - 49L) + i + l);

    Date d = {jour, mois, annee};
    return d;
}

/* Ajoute (ou retranche si negatif) un nombre de jours a une date */
Date ajouterJoursDate(Date d, int deltaJours) {
    long jdn = dateEnJoursJuliens(d) + (long)deltaJours;
    return joursJuliensEnDate(jdn);
}

/* Difference en jours entre deux dates de valeur (dernier jour exclu) :
   nbJours = dateValSuivante - dateValActuelle */
int calculerNbJours(Date dateValActuelle, Date dateValSuivante) {
    return (int)(dateEnJoursJuliens(dateValSuivante) - dateEnJoursJuliens(dateValActuelle));
}

/* Formule d'interet simple : I = (capital * taux * nbJours) / (100 * baseJours) */
double calculerInteretSimple(double capital, double tauxAnnuel, int nbJours, int baseJours) {
    if (capital <= 0.0 || tauxAnnuel < 0.0 || nbJours <= 0 || baseJours <= 0) {
        return 0.0;
    }
    return (capital * tauxAnnuel * (double)nbJours) / (100.0 * (double)baseJours);
}

/* Recalcule NjC et IC de chaque ligne selon la methode par echelle du tableau */
void actualiserEchelleInterets(CompteEpargne *c) {
    c->interetsCumules = 0.0;
    for (int i = 0; i < c->nbOps; i++) {
        if (i < c->nbOps - 1) {
            int nj = calculerNbJours(c->ops[i].dateVal, c->ops[i + 1].dateVal);
            c->ops[i].nbJours = (nj > 0) ? nj : 0;
            c->ops[i].interetPeriode = calculerInteretSimple(
                c->ops[i].soldeApres, c->tauxAnnuel, c->ops[i].nbJours, c->baseJours
            );
            c->interetsCumules += c->ops[i].interetPeriode;
        } else {
            /* La derniere ligne attend la prochaine operation ou la cloture */
            c->ops[i].nbJours = 0;
            c->ops[i].interetPeriode = 0.0;
        }
    }
}

/* Initialise le compte et ajoute l'operation initiale dans le tableau de releve */
void initialiserCompte(CompteEpargne *c, Date dateOuverture, double soldeInitial,
                       double tauxAnnuel, int baseJours, int joursBanque) {
    c->dateOuverture = dateOuverture;
    c->soldeInitial = soldeInitial;
    c->soldeCourant = soldeInitial;
    c->tauxAnnuel = tauxAnnuel;
    c->baseJours = (baseJours == 360) ? 360 : 365;
    c->joursBanque = (joursBanque >= 0) ? joursBanque : -joursBanque;
    c->interetsCumules = 0.0;
    c->nbOps = 0;

    /* Ajout de l'operation initiale en premiere ligne du releve */
    Operation opInit;
    strcpy(opInit.libelle, "Versement initial");
    opInit.dateOp = dateOuverture;
    opInit.dateVal = ajouterJoursDate(dateOuverture, c->joursBanque);
    opInit.type = INITIAL;
    opInit.debit = 0.0;
    opInit.credit = soldeInitial;
    opInit.soldeApres = soldeInitial;
    opInit.nbJours = 0;
    opInit.interetPeriode = 0.0;

    c->ops[0] = opInit;
    c->nbOps = 1;
}

void modifierJoursBanque(CompteEpargne *c, int nouveauxJours) {
    c->joursBanque = (nouveauxJours >= 0) ? nouveauxJours : -nouveauxJours;
    printf("Nombre de jours de banque mis a jour : %d\n", c->joursBanque);
}

/* Enregistre un depot (Dv = Dop + joursBanque) ou un retrait (Dv = Dop - joursBanque) */
int enregistrerOperation(CompteEpargne *c, Date dateOp, TypeOperation type, double montant) {
    if (c->nbOps >= MAX_OPERATIONS) {
        printf("Erreur : nombre maximal d'operations atteint.\n");
        return 0;
    }
    if (!dateValide(dateOp)) {
        printf("Erreur : date d'operation invalide.\n");
        return 0;
    }
    if (montant <= 0.0) {
        printf("Erreur : montant invalide.\n");
        return 0;
    }
    if (type == RETRAIT && montant > c->soldeCourant) {
        printf("Erreur : solde insuffisant (disponible : %.3f).\n", c->soldeCourant);
        return 0;
    }

    /* Regle bancaire : Credit => +joursBanque | Debit (Retrait) => -joursBanque */
    int decalage = (type == DEPOT) ? c->joursBanque : -c->joursBanque;
    Date dateValCalculee = ajouterJoursDate(dateOp, decalage);

    Date derniereDv = c->ops[c->nbOps - 1].dateVal;
    int njPrecedent = calculerNbJours(derniereDv, dateValCalculee);
    if (njPrecedent < 0) {
        printf("Erreur : la date de valeur calculee (%02d/%02d/%04d) est anterieure a la precedente (%02d/%02d/%04d).\n",
               dateValCalculee.jour, dateValCalculee.mois, dateValCalculee.annee,
               derniereDv.jour, derniereDv.mois, derniereDv.annee);
        return 0;
    }

    Operation op;
    op.dateOp = dateOp;
    op.dateVal = dateValCalculee;
    op.type = type;

    if (type == DEPOT) {
        strcpy(op.libelle, "Versement");
        op.debit = 0.0;
        op.credit = montant;
        c->soldeCourant += montant;
    } else {
        strcpy(op.libelle, "Retrait");
        op.debit = montant;
        op.credit = 0.0;
        c->soldeCourant -= montant;
    }

    op.soldeApres = c->soldeCourant;
    op.nbJours = 0;
    op.interetPeriode = 0.0;

    c->ops[c->nbOps] = op;
    c->nbOps++;

    /* Met a jour NjC et IC de l'operation precedente */
    actualiserEchelleInterets(c);

    printf("Date Op. : %02d/%02d/%04d | Date Val. : %02d/%02d/%04d | NjC periode precedente : %d j | IC : %.3f\n",
           dateOp.jour, dateOp.mois, dateOp.annee,
           dateValCalculee.jour, dateValCalculee.mois, dateValCalculee.annee,
           c->ops[c->nbOps - 2].nbJours,
           c->ops[c->nbOps - 2].interetPeriode);
    return 1;
}

/* Cloture une periode jusqu'a dateCloture (Dv = dateCloture, ajoute les interets cumules) */
void cloturerPeriode(CompteEpargne *c, Date dateCloture) {
    if (c->nbOps >= MAX_OPERATIONS) {
        printf("Erreur : nombre maximal d'operations atteint.\n");
        return;
    }
    if (!dateValide(dateCloture)) {
        printf("Erreur : date de cloture invalide.\n");
        return;
    }

    Date derniereDv = c->ops[c->nbOps - 1].dateVal;
    int nj = calculerNbJours(derniereDv, dateCloture);
    if (nj < 0) {
        printf("Erreur : la date de cloture est anterieure a la derniere date de valeur (%02d/%02d/%04d).\n",
               derniereDv.jour, derniereDv.mois, derniereDv.annee);
        return;
    }

    /* Enregistre temporairement la ligne de cloture pour calculer les interets de la derniere periode */
    Operation opClot;
    strcpy(opClot.libelle, "Capitalisation IC");
    opClot.dateOp = dateCloture;
    opClot.dateVal = dateCloture;
    opClot.type = CLOTURE;
    opClot.debit = 0.0;
    opClot.credit = 0.0;
    opClot.soldeApres = c->soldeCourant;
    opClot.nbJours = 0;
    opClot.interetPeriode = 0.0;

    c->ops[c->nbOps] = opClot;
    c->nbOps++;

    actualiserEchelleInterets(c);

    /* Capitalise les interets cumules sur la ligne de cloture */
    double interetsCapitalises = c->interetsCumules;
    c->soldeCourant += interetsCapitalises;
    c->ops[c->nbOps - 1].credit = interetsCapitalises;
    c->ops[c->nbOps - 1].soldeApres = c->soldeCourant;

    printf("Cloture au %02d/%02d/%04d (%d jours sur la derniere periode). Interets capitalises : %.3f\n",
           dateCloture.jour, dateCloture.mois, dateCloture.annee, nj, interetsCapitalises);
}

/* Choix 7 : Calcul d'interet simple hors compte d'epargne */
void calculerInteretSimpleHorsCompte(void) {
    double capital, taux;
    int modeDuree, base, nbJours = 0;

    printf("\n=== CALCUL D'INTERET SIMPLE (HORS COMPTE D'EPARGNE) ===\n");
    printf("Capital (C) : ");
    scanf("%lf", &capital);
    printf("Taux d'interet annuel i (en %%, ex: 4.5) : ");
    scanf("%lf", &taux);
    printf("Base annuelle (360 ou 365) : ");
    scanf("%d", &base);
    if (base != 360 && base != 365) {
        base = 365;
    }

    printf("Saisir la duree par : 1 = Nombre de jours | 2 = Deux dates (dernier jour exclu) : ");
    scanf("%d", &modeDuree);

    if (modeDuree == 2) {
        Date d1, d2;
        printf("Date de debut (JJ MM AAAA) : ");
        scanf("%d %d %d", &d1.jour, &d1.mois, &d1.annee);
        printf("Date de fin   (JJ MM AAAA) : ");
        scanf("%d %d %d", &d2.jour, &d2.mois, &d2.annee);

        if (!dateValide(d1) || !dateValide(d2)) {
            printf("Erreur : date invalide.\n");
            return;
        }
        nbJours = calculerNbJours(d1, d2);
        if (nbJours < 0) {
            printf("Erreur : la date de fin est anterieure a la date de debut.\n");
            return;
        }
    } else {
        printf("Nombre de jours (n) : ");
        scanf("%d", &nbJours);
    }

    double interet = calculerInteretSimple(capital, taux, nbJours, base);
    double valeurAcquise = capital + interet;

    printf("-------------------------------------------------------\n");
    printf("Nombre de jours retenu (n) : %d jours\n", nbJours);
    printf("Interet simple (I)         : %.3f\n", interet);
    printf("Valeur acquise (C + I)     : %.3f\n", valeurAcquise);
    printf("-------------------------------------------------------\n");
}

static void ecrireReleveDansFlux(const CompteEpargne *c, FILE *flux) {
    int totalJours = 0;
    double totalDebit = 0.0;
    double totalCredit = 0.0;

    fprintf(flux, "\n================================== RELEVE DE COMPTE D'EPARGNE ==================================\n");
    fprintf(flux, "Date d'ouverture     : %02d/%02d/%04d\n",
            c->dateOuverture.jour, c->dateOuverture.mois, c->dateOuverture.annee);
    fprintf(flux, "Taux annuel (TxC)    : %.2f %%\n", c->tauxAnnuel);
    fprintf(flux, "Base annuelle        : %d jours/an\n", c->baseJours);
    fprintf(flux, "Jours de banque (+/-): %d jours\n", c->joursBanque);
    fprintf(flux, "------------------------------------------------------------------------------------------------\n");
    fprintf(flux, "%-18s | %-10s | %-10s | %-9s | %-9s | %-10s | %-4s | %-8s\n",
            "Source", "Dop", "Dv", "Debit (D)", "Credit(C)", "Solde (SC)", "NjC", "IC");
    fprintf(flux, "------------------------------------------------------------------------------------------------\n");

    for (int i = 0; i < c->nbOps; i++) {
        const Operation *op = &c->ops[i];
        totalJours += op->nbJours;
        totalDebit += op->debit;
        totalCredit += op->credit;

        fprintf(flux, "%-18s | %02d/%02d/%04d | %02d/%02d/%04d | %9.3f | %9.3f | %10.3f | %4d | %8.3f\n",
                op->libelle,
                op->dateOp.jour, op->dateOp.mois, op->dateOp.annee,
                op->dateVal.jour, op->dateVal.mois, op->dateVal.annee,
                op->debit,
                op->credit,
                op->soldeApres,
                op->nbJours,
                op->interetPeriode);
    }

    fprintf(flux, "------------------------------------------------------------------------------------------------\n");
    fprintf(flux, "%-18s | %-10s | %-10s | %9.3f | %9.3f | %10.3f | %4d | %8.3f\n",
            "TOTAL", "", "", totalDebit, totalCredit, c->soldeCourant, totalJours, c->interetsCumules);
    fprintf(flux, "================================================================================================\n");
}

void afficherReleve(const CompteEpargne *c) {
    ecrireReleveDansFlux(c, stdout);
}

int exporterReleveFichier(const CompteEpargne *c, const char *nomFichier) {
    FILE *f = fopen(nomFichier, "w");
    if (f == NULL) {
        return 0;
    }
    ecrireReleveDansFlux(c, f);
    fclose(f);
    return 1;
}

void viderBuffer(void) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF) { }
}

Date saisirDate(const char *libelle) {
    Date d;
    printf("%s (JJ MM AAAA) : ", libelle);
    scanf("%d %d %d", &d.jour, &d.mois, &d.annee);
    return d;
}

int main(void) {
    CompteEpargne compte;
    Date dateOuv;
    double soldeInit, taux;
    int base = 360, joursBanque;

    printf("=== CONFIGURATION DU COMPTE D'EPARGNE ===\n");
    dateOuv = saisirDate("Date d'ouverture (operation initiale)");
    printf("Versement initial : ");
    scanf("%lf", &soldeInit);
    printf("Taux d'interet annuel TxC (en %%, ex: 2.25) : ");
    scanf("%lf", &taux);

    printf("Choisir la base annuelle en jours (360 ou 365) : ");
    scanf("%d", &base);
    if (base != 360 && base != 365) {
        printf("Valeur non standard, base 360 appliquee par defaut.\n");
        base = 360;
    }

    printf("Fixer le nombre de jours de banque (ex: 7) : ");
    scanf("%d", &joursBanque);

    initialiserCompte(&compte, dateOuv, soldeInit, taux, base, joursBanque);

    int choix;
    do {
        printf("\n--- MENU COMPTE D'EPARGNE (Jours de banque : +/-%d j) ---\n", compte.joursBanque);
        printf("1. Enregistrer un depot (Dv = Dop + %d j)\n", compte.joursBanque);
        printf("2. Enregistrer un retrait (Dv = Dop - %d j)\n", compte.joursBanque);
        printf("3. Cloturer / Capitaliser les interets a une date\n");
        printf("4. Afficher le releve de compte\n");
        printf("5. Exporter le releve dans 'releve_epargne.txt'\n");
        printf("6. Modifier le nombre de jours de banque\n");
        printf("7. Calculer un interet simple (hors compte d'epargne)\n");
        printf("0. Quitter\n");
        printf("Votre choix : ");

        if (scanf("%d", &choix) != 1) {
            viderBuffer();
            choix = -1;
            continue;
        }

        switch (choix) {
            case 1:
            case 2: {
                TypeOperation type = (choix == 1) ? DEPOT : RETRAIT;
                Date dOp = saisirDate("Date d'operation (Dop)");
                double montant;

                printf("Montant : ");
                scanf("%lf", &montant);

                if (enregistrerOperation(&compte, dOp, type, montant)) {
                    printf("Operation enregistree avec succes.\n");
                }
                break;
            }
            case 3: {
                Date dClot = saisirDate("Date de cloture / capitalisation");
                cloturerPeriode(&compte, dClot);
                break;
            }
            case 4:
                afficherReleve(&compte);
                break;
            case 5:
                if (exporterReleveFichier(&compte, "releve_epargne.txt")) {
                    printf("Releve exporte dans 'releve_epargne.txt'.\n");
                } else {
                    printf("Erreur lors de la creation du fichier.\n");
                }
                break;
            case 6: {
                int nouveauxJours;
                printf("Nouveau nombre de jours de banque (actuel : %d) : ", compte.joursBanque);
                scanf("%d", &nouveauxJours);
                modifierJoursBanque(&compte, nouveauxJours);
                break;
            }
            case 7:
                calculerInteretSimpleHorsCompte();
                break;
            case 0:
                printf("Fin du programme.\n");
                break;
            default:
                printf("Choix invalide.\n");
        }
    } while (choix != 0);

    return 0;
}