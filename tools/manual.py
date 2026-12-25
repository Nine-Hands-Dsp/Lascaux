# LASCAUX (NINE HANDS | DSP) - notice PDF en français, illustrée avec le rendu réel du plugin (tools/render).
# Usage : python3 tools/manual.py <dossier des captures (sortie de tools/render)> <fichier PDF de sortie>
import os, sys, re, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, PageTemplate, NextPageTemplate, Frame, Paragraph, Spacer, Image as RLImage,
                                Table, TableStyle, PageBreak, KeepTogether)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOTS = sys.argv[1]
OUT = sys.argv[2]
VERSION = re.search(r"project\(Lascaux VERSION ([0-9.]+)\)", open(os.path.join(ROOT, "CMakeLists.txt")).read()).group(1)
TMP = os.path.join(os.path.dirname(os.path.abspath(OUT)), "notice_tmp")
os.makedirs(TMP, exist_ok=True)

FONTS = os.path.join(ROOT, "fonts"); FONTS2 = os.path.join(ROOT, "tools", "fonts_notice")
for n, f, d in (("Pop", "Poppins-Regular", FONTS), ("PopL", "Poppins-Light", FONTS2), ("PopM", "Poppins-Medium", FONTS), ("PopB", "Poppins-Bold", FONTS),
                ("Title", "BarlowCondensed-ExtraBold", FONTS2)):
    pdfmetrics.registerFont(TTFont(n, os.path.join(d, f + ".ttf")))

ACC = colors.HexColor("#8B6CF0"); ACC_L = colors.HexColor("#CDBFFF")        # violet de Lascaux (Graphite)
DARK = colors.HexColor("#1A1C22"); GREY = colors.HexColor("#646B76"); LIGHT = colors.HexColor("#F1EDFF")
LOGO_PNG = os.path.join(TMP, "nine_hands_logo_blanc.png")
subprocess.run(["rsvg-convert", "-w", "1200", os.path.join(ROOT, "logo", "NineHandsLogoWhite.svg"), "-o", LOGO_PNG], check=True)

def shot(name): return Image.open(os.path.join(SHOTS, name)).convert("RGB")
src = shot("Lascaux_apercu_x2.png")
k = src.width / 1600.0                                  # repère de l'interface : 1600 unités de large

def annotate(im, marks, name):
    a = im.copy(); dr = ImageDraw.Draw(a)
    fnt = ImageFont.truetype(os.path.join(FONTS, "Poppins-Bold.ttf"), 40)
    for n, x, y in marks:
        cx, cy, r = x * k, y * k, 32
        dr.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255), outline=(139, 108, 240), width=5)
        dr.text((cx, cy + 1), str(n), font=fnt, fill=(60, 30, 140), anchor="mm")
    p = os.path.join(TMP, name); a.save(p); return p

U = 1600.0 / 960.0                                       # repère de la façade (960 x 540) -> repère de capture (1600 x 900)
marks960 = [(1, 350, 23), (2, 904, 23), (3, 104, 40), (4, 330, 40), (5, 224, 116), (6, 224, 284), (7, 484, 284), (8, 790, 40),
            (9, 880, 40), (10, 846, 300), (11, 30, 420), (12, 190, 397), (13, 190, 440), (14, 776, 404), (15, 776, 506)]
ann1 = annotate(src, [(n, x * U, y * U) for n, x, y in marks960], "annotated.png")

def crop_u(im, box): return im.crop(tuple(int(v * k) for v in box))
bars = os.path.join(TMP, "bars.png")
a = crop_u(src, (597, 16, 1000, 61)); b = crop_u(shot("Lascaux_status_x2.png"), (597, 16, 1000, 61))
st_img = Image.new("RGB", (a.width, a.height * 2 + 12), (255, 255, 255)); st_img.paste(a, (0, 0)); st_img.paste(b, (0, a.height + 12)); st_img.save(bars)
screen = os.path.join(TMP, "screen.png"); crop_u(src, (343, 78, 1267, 595)).save(screen)
eras = os.path.join(TMP, "eras.png")
box = (600, 300, 1267, 595)
e1 = Image.open(os.path.join(SHOTS, "Lascaux_apercu_1970s.png")).convert("RGB").crop(box)
e3 = Image.open(os.path.join(SHOTS, "Lascaux_apercu_now.png")).convert("RGB").crop(box)
e2 = Image.open(os.path.join(SHOTS, "Lascaux_apercu.png")).convert("RGB").crop(box)
ew = Image.new("RGB", (e1.width * 3 + 24, e1.height), (255, 255, 255))
for i, e in enumerate((e1, e2, e3)): ew.paste(e, (i * (e1.width + 12), 0))
ew.save(eras)

# ---------- couverture : fenêtre détourée (coins arrondis) sur fond noir, reflet au sol, halo bleu très doux ----------
cutw, cuth = src.size
rmask = Image.new("L", src.size, 0); ImageDraw.Draw(rmask).rounded_rectangle((0, 0, cutw - 1, cuth - 1), radius=int(10 * k), fill=255)
cut = Image.new("RGBA", src.size, (0, 0, 0, 0)); cut.paste(src, (0, 0), rmask)
cw, ch = cut.size
pad = int(cw * 0.10)
canvas = Image.new("RGBA", (cw + 2 * pad, int(ch * 1.30) + pad), (0, 0, 0, 255))
yy, xx = np.mgrid[0:canvas.height, 0:canvas.width].astype(np.float64)
gcx, gcy = canvas.width / 2, pad + ch * 0.45
glow = np.exp(-(((xx - gcx) / (cw * 0.52)) ** 2 + ((yy - gcy) / (ch * 0.7)) ** 2)) * 34
edge = np.clip(np.minimum.reduce([xx, canvas.width - 1 - xx, yy, canvas.height - 1 - yy]) / (pad * 0.9), 0, 1)
glow *= edge ** 2
halo = np.dstack([glow * 1.0, glow * 0.58, glow * 0.12, np.full_like(glow, 255)]).astype(np.uint8)
canvas = Image.alpha_composite(canvas, Image.fromarray(halo, "RGBA"))
refl = cut.transpose(Image.FLIP_TOP_BOTTOM)
ra = np.array(refl).astype(np.float64)
fade = np.clip(1 - np.arange(refl.height) / (refl.height * 0.30), 0, 1) ** 1.6 * 0.22
ra[..., 3] *= fade[:, None]
canvas.alpha_composite(Image.fromarray(ra.astype(np.uint8), "RGBA"), (pad, pad + ch + 6))
canvas.alpha_composite(cut, (pad, pad))
canvas = canvas.crop((0, 0, canvas.width, pad + int(ch * 1.28)))
cover = os.path.join(TMP, "cover_cutout.png"); canvas.convert("RGB").save(cover)
COVER_PAD, COVER_CW, COVER_CH = pad, cw, ch

def img(path, width):
    im = Image.open(path); h = width * im.height / im.width
    return RLImage(path, width=width, height=h)

# ---------- styles ----------
st = {
    "h1": ParagraphStyle("h1", fontName="PopB", fontSize=20, leading=24, textColor=ACC, spaceAfter=8, spaceBefore=4, keepWithNext=1),
    "h2": ParagraphStyle("h2", fontName="PopM", fontSize=13, leading=17, textColor=DARK, spaceAfter=4, spaceBefore=10, keepWithNext=1),
    "p": ParagraphStyle("p", fontName="Pop", fontSize=9.6, leading=14, textColor=DARK, spaceAfter=5),
    "small": ParagraphStyle("small", fontName="Pop", fontSize=8.2, leading=11.5, textColor=GREY, spaceAfter=6),
    "cell": ParagraphStyle("cell", fontName="Pop", fontSize=8.4, leading=11, textColor=DARK),
    "cellb": ParagraphStyle("cellb", fontName="PopM", fontSize=8.4, leading=11, textColor=DARK),
}
def P(t, s="p"): return Paragraph(t, st[s])
def bullets(items): return [P("&bull;&nbsp;&nbsp;" + i) for i in items]
def table(rows, widths, header=True):
    data = [[P(c, "cellb" if (header and r == 0) else "cell") for c in row] for r, row in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [("VALIGN", (0, 0), (-1, -1), "TOP"), ("LINEBELOW", (0, 0), (-1, -1), 0.3, colors.HexColor("#D5DDE5")),
             ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3)]
    if header: style += [("BACKGROUND", (0, 0), (-1, 0), LIGHT), ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACC)]
    t.setStyle(TableStyle(style)); return t

W = A4[0] - 36 * mm
f = [NextPageTemplate("p"), Spacer(1, 1), PageBreak()]


# ---------- 1. Présentation ----------
f.append(P("1. Présentation", "h1"))
f += [P("<b>Lascaux</b> est une reverb algorithmique de studio : <b>22 modes VINTAGE</b> qui retrouvent le son des reverbs numériques des années 70 et 80, trois couleurs d'époque (<b>1970s</b>, <b>1980s</b>, <b>NOW</b>), et <b>9 reverbs de légende des grands studios</b> : plaque d'acier, premières reverbs numériques, halls, ambiance et programme non linéaire de batterie, hall haut de gamme moderne, chambre d'écho en béton et ressort."),
      P("Le moteur est un réseau de 16 lignes à retard en rétroaction, avec une matrice sans perte, des lignes modulées et un amortissement en trois bandes. Cet amortissement est calculé sur la longueur réelle de chaque tour de boucle : le temps de déclin mesuré est celui affiché (écart moyen de 4 %, de 0,3 à 3 s). Tous les modes et toutes les époques sortent au même niveau, à 0,5 dB près. Les réflexions précoces, la diffusion, la modulation et la montée de la queue changent avec chaque mode."),
      P("Il s'agit d'une interprétation de NINE HANDS | DSP, construite d'après le comportement et le son connus de ces machines, et non d'après leur code, qui n'est pas public.", "small")]

# ---------- 2. Installation ----------
f.append(P("2. Installation", "h1"))
f.append(P("Windows", "h2"))
f.append(P("Téléchargez <b>Lascaux-VST3-Windows.zip</b>, décompressez-le et copiez le dossier <b>Lascaux.vst3</b> dans <b>C:\\Program Files\\Common Files\\VST3</b>."))
f.append(P("macOS", "h2"))
f.append(P("Téléchargez <b>Lascaux-VST3-macOS.zip</b>, décompressez-le et copiez <b>Lascaux.vst3</b> dans <b>~/Library/Audio/Plug-Ins/VST3</b> (binaire universel Apple Silicon et Intel). Le plugin est signé ad hoc : au premier lancement, autorisez-le si besoin dans Réglages Système &gt; Confidentialité et sécurité."))
f.append(P("Dans Reaper", "h2"))
f.append(P("Options &gt; Preferences &gt; Plug-ins &gt; VST : <b>Re-scan</b>. Lascaux apparaît sous le nom <b>Lascaux (Nine Hands DSP)</b>, dans le dossier <b>Nine Hands DSP</b>. Il accepte une entrée mono ou stéréo et sort toujours en stéréo. Il n'ajoute aucune latence."))
f.append(PageBreak())

# ---------- 3. Façade ----------
f.append(P("3. La façade", "h1"))
f.append(img(ann1, W * 0.76)); f.append(Spacer(1, 1 * mm))
f.append(table([["N°", "Élément", "Rôle"],
      ["1", "Barre de presets", "Flèches : preset précédent / suivant ; clic sur le nom : liste des presets. Devient la ligne d'état pendant un réglage."],
      ["2", "Interrupteur général", "Allume ou contourne Lascaux (fondu de 30 ms vers le son direct). Clic droit : MIDI Learn."],
      ["3", "MODES", "Les 31 modes en deux onglets, VINTAGE et STUDIO LEGENDS, avec leur époque ou leur année. Clic sur un mode pour le choisir ; clic droit : liste complète et MIDI Learn."],
      ["4", "Fiche du mode", "Nom, inspiration, caractère et étiquette technique (type d'espace, modulation, dispersion) ; en dessous, l'époque choisie (ERA)."],
      ["5", "Carte du déclin", "La vraie réponse impulsionnelle du moteur, recalculée à chaque réglage (section 5)."],
      ["6", "DECAY / FREQUENCY", "Le temps de déclin selon la fréquence, avec quatre poignées pour les graves, les aigus et les coupe-bas / coupe-haut (section 5)."],
      ["7", "SPACE & MOTION", "Le spectre de la reverb en direct."],
      ["8", "Vu-mètres", "IN (entrée L / R), WET (reverb seule), OUT (sortie L / R), crêtes maintenues 1,5 s et valeur de crête en dessous."],
      ["9", "Déclin", "RT60 à 1 kHz (ou longueur du gate en Nonlin), RT60 mesuré sur la réponse impulsionnelle, déclin à 150 Hz et à 8 kHz, pré-délai (SYNC et la valeur de note quand il suit le tempo), largeur de sortie et réduction du DUCK en direct."],
      ["10", "FREEZE et CLEAR", "FREEZE tient la queue indéfiniment (HOLDING) : l'entrée se ferme, vous pouvez jouer par-dessus la nappe ; second clic pour la relâcher. Clic droit : MIDI Learn (pédale du pédalier). Sans effet en Nonlin. CLEAR coupe la queue en 15 ms et repart à vide."],
      ["11", "DECAY", "Temps de déclin (RT60) des médiums, de 0,1 à 100 s. En Nonlin, longueur du gate."],
      ["12", "Époque (COLOR)", "1970s, 1980s ou NOW (section 4), avec l'explication à côté. Les graphes de l'écran prennent la teinte de l'époque : ambre, vert, violet."],
      ["13", "Rangée de potards", "PREDELAY (0 à 500 ms, ou calé sur le tempo : clic droit &gt; Tempo Sync, de 1/64 à 1/4 avec triolets et pointées), SIZE (taille de l'espace), ATTACK (montée et équilibre réflexions / queue), EARLY DIFF et LATE DIFF (diffusion des réflexions et de la queue), MOD RATE (0,01 à 10 Hz) et MOD DEPTH (modulation), LOW CUT et HIGH CUT (12 dB/oct, sur la reverb seule)."],
      ["14", "MIX, DUCK et WIDTH", "MIX : mélange son direct / reverb à puissance constante. DUCK : la reverb s'efface sous le son direct (jusqu'à −24 dB) et revient dans les silences : une voix ou un solo reste net, la queue remplit les respirations. WIDTH : largeur stéréo de la reverb, de 0 (mono) à 150 %."],
      ["15", "MIX LOCK, WET ONLY, MONO", "MIX LOCK : les presets gardent votre MIX. WET ONLY : passe le MIX à 100 % (second clic : revient au réglage précédent). MONO : reverb mono (second clic : largeur précédente)."]],
      [9 * mm, 32 * mm, W - 41 * mm]))

# ---------- 4. Modes et couleurs ----------
f.append(PageBreak())
f.append(P("4. Les 31 modes et les 3 couleurs", "h1"))
f.append(P("VINTAGE : les reverbs numériques des années 70 et 80", "h2"))
f.append(table([["Mode", "Caractère"],
      ["Concert Hall", "Hall de la fin des années 70 et du début des années 80 : image immense, densité réglable de clairsemée à très dense, chorus riche."],
      ["Bright Hall", "Concert Hall plus brillant dès l'attaque, chorus plus profond."],
      ["Plate", "Plaque numérique du début des années 80 : très diffuse, brillante, dense, chorusée."],
      ["Room", "Pièce du début des années 80 : diffusion moyenne, plus sombre."],
      ["Chamber", "Chambre dense et transparente, moins colorée que Plate ou Room."],
      ["Random Space", "Hall aléatoire de la fin des années 80, très diffusé : profond, large, attaque lente."],
      ["Chorus Space", "Random Space avec une modulation en chorus."],
      ["Ambience", "Réflexions précoces qui bougent dans le temps, plus une queue ; ATTACK règle l'équilibre."],
      ["Sanctuary", "Reverb numérique européenne des années 70 : réflexions distinctes, montée rapide, son désaccordé, réduction de bits."],
      ["Dirty Hall", "Artefacts du début des années 80 : hall chaud, granuleux, brut."],
      ["Dirty Plate", "Plaque numérique ancienne avec les artefacts Dirty : large, reflet métallique."],
      ["Smooth Plate", "Plaque moderne et transparente : déclin lisse à toutes les tailles, sans reflet métallique."],
      ["Smooth Room", "Pièce / hall de la fin des années 80, clair et peu coloré."],
      ["Smooth Random", "Pièce ou hall aléatoire, de minuscule à immense : attaque serrée, déclin lisse."],
      ["Nonlin", "Reverbs gate, reverse et non linéaires. DECAY = longueur, SIZE = densité, ATTACK : 0 = gate plat, 50 % = déclin tronqué, 100 % = reverse."],
      ["Chaotic Hall", "Concert Hall avec le wow &amp; flutter d'un écho à bande : riche et chaud."],
      ["Chaotic Chamber", "Chambre sans dimension, wow &amp; flutter et légère saturation de bande."],
      ["Chaotic Neutral", "Architecture sans couleur avec modulation chaotique : sonne comme l'entrée, avec de la reverb."],
      ["Cathedral", "Grand mais clair, chute réaliste des aigus, modulation d'ensemble."],
      ["Palace", "Simulateur de pièce des années 80, plus dense : ouvert et réaliste, de la pièce à la cathédrale."],
      ["Retro Chamber", "Chambre de la fin des années 70, reconstruite : diffusion imbriquée, modulation riche et égale, déclins courts nets, filtre d'ouverture en 1970s et 1980s."],
      ["Retro Hall", "Hall du milieu des années 80, reconstruit : ouvert et spacieux, moins métallique, déclin précis même très court, filtre d'ouverture en 1970s et 1980s."]],
      [32 * mm, W - 32 * mm]))
f.append(P("STUDIO LEGENDS : les reverbs des grands studios", "h2"))
f.append(table([["Mode", "Époque", "Caractère"],
      ["Steel Plate", "Plaque d'acier des années 50", "Attaque dense instantanée, dispersion qui chatoie, graves courts comme une vraie plaque."],
      ["First Digital", "Premières reverbs numériques (milieu des années 70)", "Sombre (bande limitée à 12 kHz), dense, mouvement d'ensemble riche, réduction de bits."],
      ["Grain Hall", "Hall numérique de la fin des années 70", "Queue granuleuse et chorusée : le son de la fin des années 70."],
      ["Studio Hall", "Hall aléatoire du milieu des années 80", "Poli, large, modulation aléatoire : la référence de la pop et du cinéma."],
      ["Drum Ambience", "Ambiance du début des années 80", "Champ précoce dense et mobile qui épaissit batterie et voix."],
      ["Drum Nonlin", "Programme non linéaire du début des années 80", "Le gate de caisse claire des années 80, reverse avec beaucoup d'ATTACK."],
      ["Modern Hall", "Hall haut de gamme moderne", "Ultra dense dès les premières réflexions, lisse, presque sans modulation : déclin quasi naturel."],
      ["Echo Chamber", "Chambres d'écho en béton des studios historiques", "Haut-parleur, pièce et micros : dense, sans modulation, bande 80 Hz - 9,5 kHz."],
      ["Spring Tank", "Bac à ressorts (studio et ampli)", "Dispersion en « chirp », goutte d'eau du ressort, bande de 140 Hz à 4,8 kHz."]],
      [30 * mm, 46 * mm, W - 76 * mm]))
f.append(KeepTogether([P("Les trois couleurs d'époque", "h2"), img(eras, W), Spacer(1, 2 * mm), table([["Couleur", "Ce qui change"],
      ["1970s", "Le cœur tourne à fréquence réduite (environ 22 à 24 kHz) avec des filtres elliptiques : bande passante de 10 kHz, comme les premières reverbs numériques. Modulation à pas grossier, interpolation linéaire, calcul en virgule fixe d'environ 11 bits à gain variable. Au-dessus de 11 kHz, il reste environ 40 dB de moins qu'en NOW."],
      ["1980s", "Pleine bande, mais la modulation reste sombre et bruitée (pas de 8 échantillons, légère gigue), interpolation linéaire, calcul 13 bits à gain variable : le grain des machines des années 80."],
      ["NOW", "Pleine bande, double précision, interpolation passe-tout des lignes (gain exactement 1 : les aigus ne s'usent pas à chaque passage dans la boucle, le déclin à 12 kHz est le même qu'à 1 kHz), modulation propre à chaque échantillon : le son le plus net."]],
      [20 * mm, W - 20 * mm]),
      P("La réduction de bits garde 11 ou 13 bits de mantisse : elle donne du grain sans raccourcir la queue ni faire « tourner en rond » le signal. Le temps de déclin reste le même dans les trois couleurs, et changer de mode ou d'époque ne change pas le volume (égalisation de niveau, à 0,5 dB près).", "small")]))

# ---------- 5. Écran ----------
f.append(P("5. L'écran", "h1"))
f.append(img(screen, W * 0.8))
f += bullets(["<b>Carte du déclin</b> : la réponse impulsionnelle réelle de Lascaux, calculée en arrière-plan par le moteur lui-même à chaque réglage (mode, couleur, taille, déclin, diffusion…). On y lit le son direct (DRY), le pré-délai (PRE), les premières réflexions (points), la queue, et la ligne pointillée du <b>RT60 mesuré</b>, aussi affiché à droite.",
              "<b>DECAY / FREQUENCY</b> : le temps de déclin de 20 Hz à 20 kHz, calculé avec les filtres exacts de la boucle. Poignée de gauche (rond) : fréquence de transition du grave (Bass Xover, 100 Hz à 2 kHz) à l'horizontale, multiplicateur de déclin du grave (Bass Mult, 0,25x à 4x) à la verticale. Poignée de droite (rond) : fréquence d'amortissement des aigus (High Freq, 1 à 20 kHz) à l'horizontale, atténuation des aigus à chaque passage dans la boucle (High Shelf, −24 à 0 dB) à la verticale. Plus la taille est petite, plus les passages sont nombreux, donc plus les aigus s'éteignent vite, comme dans une vraie pièce.",
              "<b>Triangles</b> : les coupe-bas et coupe-haut, les mêmes que les potards LOW CUT et HIGH CUT ; les zones coupées sont assombries.",
              "Molette sur une poignée : réglage vertical (ou fréquence pour les triangles). Double-clic : valeurs par défaut. Clic droit : MIDI Learn de la fréquence (Maj + clic droit : du multiplicateur ou de l'atténuation).",
              "<b>SPACE & MOTION</b> : le spectre de la reverb en direct (en 1970s, on voit la coupure à 10 kHz)."])

# ---------- 6. MIDI ----------
f.append(P("6. MIDI et automation", "h1"))
f += bullets(["Tous les réglages sont automatisables dans le DAW : Mix, Predelay, Decay, Size, Attack, Early Diffusion, Late Diffusion, Mod Rate, Mod Depth, High Cut, Low Cut, Bass Mult, Bass Xover, High Shelf, High Freq, Width, Mode, Color, Power, Duck, Freeze, Predelay Sync.",
              "<b>MIDI Learn</b> : clic droit sur un potard, sur la liste des modes, sur une époque, sur l'interrupteur général, sur FREEZE ou sur une poignée de l'écran &gt; <b>MIDI Learn</b>, puis bougez la pédale d'expression ou le bouton MIDI. Le menu principal (clic droit ailleurs) &gt; <b>MIDI</b> permet d'annuler un apprentissage ou d'effacer toutes les assignations. La ligne d'état affiche MIDI LEARN puis le CC appris.",
              "Aucun CC n'est assigné par défaut. <b>Clear MIDI</b> retire une assignation, <b>Clear All MIDI</b> les retire toutes. Les assignations sont sauvegardées avec le projet.",
              "La course réelle de la pédale d'expression est apprise : une pédale qui n'envoie que 2 à 116 atteint quand même 0 et 100 %. PREDELAY, SIZE, MIX, WIDTH et les filtres sont lissés : pas de clic.",
              "Changer de mode ou de couleur en jouant ne coupe rien : la queue de l'ancien mode continue et s'efface en 1,2 s pendant que le nouveau démarre."])

# ---------- 7. Fenêtre ----------
f.append(P("7. Fenêtre et ligne d'état", "h1"))
wt = Table([[[P("La fenêtre s'ouvre à la taille par défaut (<b>60 %</b>) et ne peut pas être réduite en dessous. Clic droit &gt; <b>Plugin Size</b> : 60 %, 75 % ou 100 % pour cette fenêtre, et <b>Default Size</b> pour toutes les nouvelles fenêtres ; le coin en bas à droite agrandit jusqu'à 150 % en gardant les proportions. Clic droit &gt; <b>Glow Intensity</b> : 25, 50, 75 ou 100 % pour l'intensité des halos (anneaux des potards, LED, courbes, boutons)."),
              P("La <b>barre de presets</b> et la <b>ligne d'état</b> partagent la même pastille. Dès qu'un réglage bouge, la ligne d'état prend sa place avec la valeur en direct ; elle s'efface 2,5 s après le dernier mouvement. Un clic sur la pastille fait revenir la barre de presets. Chaque potard affiche aussi sa valeur dans une pastille au bout de son anneau lumineux.")],
             [img(bars, 66 * mm), P("Au repos (barre de presets) et pendant un réglage (ligne d'état).", "small")]]], colWidths=[W - 70 * mm, 70 * mm])
wt.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (0, 0), 0)]))
f.append(wt)
f.append(P("Souris : glisser verticalement sur un potard (Maj : réglage fin), molette, double-clic pour la valeur par défaut, clic droit pour le MIDI. Clic droit ailleurs : menu principal (presets, mode, époque, <b>Mix Lock</b>, <b>Clear Reverb Tail</b>, MIDI, taille, Glow). <b>Mix Lock</b> garde votre réglage de MIX quand vous changez de preset : pratique en insert sur une piste."))

# ---------- 8. Presets ----------
f.append(P("8. Presets", "h1"))
f.append(P("Flèches de la barre de presets, clic sur son nom, clic droit &gt; Factory presets, ou menu de presets du DAW. Un astérisque après le nom signale un preset modifié. <b>Save Preset...</b> et <b>Load Preset...</b> enregistrent et rechargent vos réglages (fichiers .lascaux, dossier Documents/Nine Hands DSP/Lascaux par défaut)."))
PRESETS = [
 ("Default", "Concert Hall, 1980s, DECAY 2,5 s, SIZE 50 %, PREDELAY 10 ms, MIX 35 %."),
 ("Big Vocal Hall", "Concert Hall 1980s, 3,2 s, grande taille, 28 ms de pré-délai, coupe-bas 120 Hz."),
 ("Bright Pop Hall", "Bright Hall NOW, 2,4 s, brillant et aéré."),
 ("Vocal Plate", "Plate 1980s, 1,8 s, coupe-bas 180 Hz : la plaque des voix."),
 ("Snare Room", "Room 1980s, 0,7 s, attaque franche : de l'air autour de la caisse claire."),
 ("Tight Chamber", "Chamber NOW, 1,1 s : profondeur discrète."),
 ("Deep Random Space", "Random Space 1980s, 6 s, très grand, attaque lente."),
 ("Chorus Pad Space", "Chorus Space 1980s, 8 s, modulation profonde : nappes et synthés."),
 ("Air Ambience", "Ambience NOW, 0,9 s : ajoute de l'air sans queue visible."),
 ("Sanctuary 70s", "Sanctuary 1970s, 4 s : la reverb numérique allemande des années 70."),
 ("Dirty Synth Hall", "Dirty Hall 1970s, 5,5 s : grain et profondeur pour les synthés."),
 ("Metal Sheen Plate", "Dirty Plate 1980s, 2,6 s : reflet métallique."),
 ("Smooth Vocal Plate", "Smooth Plate NOW, 2,2 s, 22 ms : plaque moderne transparente."),
 ("Clear Room", "Smooth Room NOW, 1,2 s."),
 ("Smooth Random Huge", "Smooth Random NOW, 12 s, taille maximale."),
 ("Gated Drums", "Nonlin 1980s, ATTACK 0 : gate plat sur la batterie."),
 ("Reverse Swell", "Nonlin NOW, ATTACK 100 % : reverse qui monte vers la note."),
 ("Tape Hall", "Chaotic Hall 1980s, 4 s : hall à la bande."),
 ("Tape Chamber", "Chaotic Chamber 1980s, 1,6 s."),
 ("Neutral Glue", "Chaotic Neutral NOW, 1,4 s, MIX 15 % : liant de mix discret."),
 ("Cathedral", "Cathedral NOW, 9 s, 40 ms de pré-délai."),
 ("Palace", "Palace NOW, 3 s."),
 ("Steel Vocal Plate", "Steel Plate NOW, 2 s, 30 ms, coupe-bas 200 Hz : la plaque des voix classiques."),
 ("Steel Snare Plate", "Steel Plate NOW, 1,4 s, coupe-bas 250 Hz."),
 ("First Digital Dream", "First Digital 1980s, 4,5 s : sombre et rêveur."),
 ("Grain Large Hall", "Grain Hall 1970s, 3,4 s : le grand hall de la fin des années 70."),
 ("Studio Random Hall", "Studio Hall 1980s, 2,8 s, 22 ms, coupe-bas 120 Hz."),
 ("Studio Ballad Hall", "Studio Hall NOW, 4,2 s, 45 ms : ballades et cordes."),
 ("Drum Ambience", "Drum Ambience 1980s, 0,6 s : épaissit la batterie."),
 ("Nonlin 80s Snare", "Drum Nonlin 1980s, 1,1 s : la caisse claire gatée des années 80."),
 ("Modern Concert Hall", "Modern Hall NOW, 2,9 s, 24 ms : hall haut de gamme naturel."),
 ("Modern Vocal Hall", "Modern Hall NOW, 2,1 s, 35 ms, coupe-bas 180 Hz."),
 ("Studio Echo Chamber", "Echo Chamber NOW, 1,9 s : chambre d'écho en béton."),
 ("Surf Spring", "Spring Tank NOW, 2,2 s, MIX 35 % : ressort surf."),
 ("70s Lo-Fi Plate", "Plate 1970s, 2,5 s : plaque à 10 kHz de bande."),
 ("Guitar Ambient Wash", "Chorus Space NOW, 14 s, attaque lente, modulation profonde : nappe de guitare."),
 ("Retro Chamber Vocal", "Retro Chamber 1980s, 1,6 s, 20 ms, coupe-bas 160 Hz : chambre chaude pour la voix."),
 ("Retro Chamber Short", "Retro Chamber 1970s, 0,45 s : ambiance courte et nette."),
 ("Retro Hall Strings", "Retro Hall 1980s, 3,6 s, 30 ms : cordes et pianos."),
 ("Retro Hall Synth Pad", "Retro Hall 1970s, 9 s, modulation profonde : nappes de synthé."),
 ("Ducked Vocal Hall", "Studio Hall NOW, 2,6 s, DUCK −8 dB : la voix reste devant, la queue remplit les respirations."),
 ("Ducked Guitar Plate", "Smooth Plate NOW, 2,4 s, DUCK −10 dB : un solo de guitare net."),
 ("Synced Slap Room", "Smooth Room 1980s, 0,8 s, pré-délai calé sur la double croche (1/16)."),
]
f.append(table([["Preset", "Réglages"]] + [[a, b] for a, b in PRESETS], [38 * mm, W - 38 * mm]))

# ---------- 9. Conseils ----------
f.append(P("9. Conseils d'utilisation", "h1"))
f += bullets(["En mixage, placez Lascaux sur une piste d'envoi (bus) avec <b>MIX à 100 %</b>, puis dosez avec les envois de Reaper : plusieurs pistes partagent le même espace.",
              "En insert sur une piste, allumez <b>Mix lock</b> pour essayer les presets sans que le MIX change.",
              "Sur les voix : PREDELAY entre 20 et 40 ms et LOW CUT entre 150 et 250 Hz gardent la voix devant et le bas du mix propre.",
              "Pour une guitare dans Reaper, Lascaux se place après Ampire et Impulse, comme une reverb de studio sur la prise d'ampli. Sur une 7 cordes en Sol ou plus bas, montez LOW CUT (150 à 300 Hz) : la reverb ne brouille pas le grave des riffs.",
              "Pour une nappe ambient : Chorus Space ou Random Space, DECAY 8 à 20 s, ATTACK haut, MOD DEPTH haut, couleur 1980s.",
              "Sur un solo ou une voix chargée, montez <b>DUCK</b> (6 à 12 dB) : la reverb se retire pendant le jeu et s'épanouit dans les silences.",
              "Pour un son ambient : jouez un accord, appuyez sur <b>FREEZE</b> (ou sur la pédale apprise en MIDI) et jouez par-dessus la nappe tenue.",
              "Pour une reverb qui respire avec le morceau : clic droit sur PREDELAY &gt; <b>Tempo Sync</b> (1/16 ou 1/8 sur la voix).",
              "Pour un son des années 80 : 1980s ou 1970s, modes Dirty, Grain Hall, Retro Hall ou Drum Nonlin. Pour un son moderne et invisible : NOW avec Smooth Plate, Modern Hall ou Chaotic Neutral."])

# ---------- 10. Caractéristiques ----------
f.append(KeepTogether([P("10. Caractéristiques techniques", "h1"), table([
    ["Format", "VST3 (Windows 64 bits, macOS universel), entrée mono ou stéréo, sortie stéréo, latence nulle"],
    ["Moteur", "Réseau de 16 lignes à retard en rétroaction, matrice de Hadamard orthonormée, lignes modulées à interpolation passe-tout, amortissement 3 bandes calculé pour le RT60 exact, passe-tout de diffusion et dispersion dans la boucle, 3 prises de sortie par ligne (densité d'échos x3), décorrélation permanente contre les résonances métalliques ; tous les réglages glissent sans palier (automation sans grésillement)"],
    ["Modes", "31 : 22 VINTAGE et 9 STUDIO LEGENDS ; changement sans coupure (la queue de l'ancien mode s'efface en 1,2 s) ; même niveau dans tous les modes et toutes les époques (à 0,5 dB près)"],
    ["Couleurs", "1970s (cœur à ~22-24 kHz, bande 10 kHz, 11 bits), 1980s (pleine bande, modulation sombre, 13 bits), NOW (double précision, interpolation passe-tout)"],
    ["Réglages", "DECAY 0,1 à 100 s, PREDELAY 0 à 500 ms ou calé sur le tempo (1/64 à 1/4), FREEZE, DUCK 0 à −24 dB, SIZE, ATTACK, EARLY / LATE DIFF, MOD RATE 0,01 à 10 Hz, MOD DEPTH, LOW CUT / HIGH CUT 12 dB/oct, BASS MULT 0,25x à 4x, BASS XOVER, HIGH SHELF, HIGH FREQ, WIDTH 0 à 150 %, MIX à puissance constante"],
    ["Mesures", "RT60 mesuré / réglé : écart moyen de 4 % de 0,3 à 3 s et de SIZE 0 à 100 % (contre 10 % en 1.1), graves et aigus conformes à la courbe de l'écran ; niveau de la reverb identique à 0,5 dB près dans les 31 modes et les 3 époques ; FREEZE : −3 dB en 30 s ; stable à DECAY 100 s, BASS 4x et de 44,1 à 192 kHz"],
    ["Processeur", "Environ 3,3 % d'un cœur à 48 kHz (1,4 % en 1970s) ; aucune allocation ni calcul lourd dans le thread audio"],
    ["MIDI", "MIDI Learn sur tous les réglages, aucun CC par défaut"],
    ["Interface", "Même gabarit que Timeless : liste des modes, carte du déclin calculée par le moteur, déclin selon la fréquence, spectre, vu-mètres, RT60 mesuré ; 60 / 75 / 100 %, jusqu'à 150 %, jamais sous 60 % ; anti-gel v2 sous Windows"]],
    [30 * mm, W - 30 * mm], header=False)]))

def deco(c, doc):
    c.saveState()
    c.setFillColor(DARK); c.rect(0, A4[1] - 6 * mm, A4[0], 6 * mm, stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, A4[1] - 6.8 * mm, A4[0], 0.8 * mm, stroke=0, fill=1)
    c.setFont("Pop", 7.5); c.setFillColor(GREY)
    c.drawString(18 * mm, 10 * mm, "Lascaux (Nine Hands DSP) · v" + VERSION)
    c.drawRightString(A4[0] - 18 * mm, 10 * mm, str(doc.page))
    c.restoreState()

# ---- Couverture « minimale » (modèle 6) : gabarit fixe commun à toutes les notices ----
COVER_NAME = "LASCAUX"; COVER_SUB = "Reverb de studio"
PEDAL_H, PEDAL_MAXW, PEDAL_TOP = 82 * mm, 115 * mm, 84 * mm
LANG_TOP = 18 * mm
NAME_TOP, NAME_PT = 194 * mm, 30
SUB_TOP, SUB_PT = 208 * mm, 10
LOGO_W, LOGO_BOTTOM = 38 * mm, 22 * mm
BAND_H = 3 * mm
def cover_bg(c, doc):
    c.saveState(); c.setFillColor(colors.black); c.rect(0, 0, A4[0], A4[1], stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, 0, A4[0], BAND_H, stroke=0, fill=1)
    def line(text, top, font, size, cs, col):
        w = pdfmetrics.stringWidth(text, font, size) + cs * (len(text) - 1)
        t = c.beginText((A4[0] - w) / 2, A4[1] - top - size * 0.8); t.setFont(font, size); t.setCharSpace(cs)
        t.setFillColor(col); t.textOut(text); c.drawText(t)
    line("FRANÇAIS", LANG_TOP, "PopM", 8.5, 0, ACC_L)
    ci = Image.open(cover); iw, ih = ci.size
    kk = min(PEDAL_H / COVER_CH, PEDAL_MAXW / COVER_CW)
    dw, dh = iw * kk, ih * kk
    y0 = A4[1] - (PEDAL_TOP + (PEDAL_H - COVER_CH * kk) / 2) + COVER_PAD * kk
    c.drawImage(cover, (A4[0] - dw) / 2, y0 - dh, dw, dh)
    line(COVER_NAME, NAME_TOP - NAME_PT * 0.02, "Title", NAME_PT, NAME_PT * 0.5, colors.white)
    line(COVER_SUB, SUB_TOP, "Pop", SUB_PT, 1.5, colors.HexColor("#BDC4B8"))
    lw, lh = Image.open(LOGO_PNG).size
    c.drawImage(LOGO_PNG, (A4[0] - LOGO_W) / 2, LOGO_BOTTOM, LOGO_W, LOGO_W * lh / lw, mask="auto")
    c.restoreState()

doc = BaseDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm, topMargin=16 * mm, bottomMargin=18 * mm,
                      title="LASCAUX - Notice v" + VERSION, author="NINE HANDS | DSP")
doc.addPageTemplates([PageTemplate(id="cover", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="fc")], onPage=cover_bg),
                      PageTemplate(id="p", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")], onPage=deco)])
doc.build(f)
print(OUT)
