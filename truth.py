"""Hand-read midpoints of the resting main flippers (960x540). Used only for scoring, never by the detector."""
P = {"pokemon":((449,430),(509,430)),"silverball":((727,519),(792,521)),"summer_backhand_35":((468,521),(537,521)),"nepl1":((470,507),(542,507)),"winter_main_35":((467,518),(545,518)),
"nascar":((497,443),(555,443)),"pinburgh":((529,463),(580,463)),"nyc_satin_35":((762,497),(842,497)),"nyc2023_35":((477,497),(543,497)),"nyc2023_60":((478,494),(538,494)),"winter_classics_35":((463,502),(545,502)),
"winter_classics_60":((459,502),(540,500)),"globetrotters_35":((471,498),(545,498)),"nyc_argosy":((760,492),(822,488)),"tron":((736,500),(804,500)),"nyc_monaco":((770,492),(840,490)),"nyc_wizard":((752,490),(822,490)),
"ironman":((756,477),(816,478)),"asteroid":((498,433),(573,433)),"clash_battle_60":((497,413),(562,411)),"clash_finals_35":((497,445),(555,446)),"clash_finals_60":((498,468),(559,468)),"dnd":((491,434),(552,430)),
"paragon":((765,455),(820,455)),"summer_open_35":((478,508),(542,506)),"sinbad":((477,397),(541,393)),"dolly":((470,413),(528,413)),"transformers":((512,466),(560,464))}
IDLE = {"nyc_satin_60","globetrotters_60","clash_battle_35","summer_open_60","summer_backhand_60","winter_main_60"}
def look(n):
    if n in IDLE: return ()
    return P.get(n) or P.get(n.rsplit("_", 1)[0])
