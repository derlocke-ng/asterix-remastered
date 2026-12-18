/* Medium single-player inputs starting where village() leaves off.
 * One symbol holds route_button() for 12 DOS frames. A slash changes
 * the rest of that stage to 3 frames per symbol (the last jump at Port).
 * Sports events use reactive controls in campaign.c. */
static const struct {
    int level, next;
    const char *buttons[2]; /* Obelix, Asterix */
} stages[] = {
    {21, 2, { /* CLIFF */
        "rrrrrjrrrrrrrjrrrrrjrrrrpjrrrrrrjrrrrr_j_rrjruuuklllk_lkllelJ_uuukllllll_Bllelllllllklll"
        "kllkllellllllllkUuuuuurjrrrjrl_rrrrrrjrrrrrr_rrjrrrrrjrrrrrrrrrrjrUUulklllklllllllklll_l"
        "lklklllllllllklllllkllllkllrJllll",
        "rrrrrjrrprrrrjrprrrjrrrrpbrrrrrjrrrrjpprrrjrruukllk_l_lklPuuukllllkllmlmllllllkllklllmlm"
        "llllllkuuuuuujrrVjVrV_rjrrrrrrPrjrVjrrrrrrjrrVVrjrrrVrrjrrrrrrrrrjrUuuklllllkllllllkllll"
        "klllklllllllklllllkllllklllJllll"
    }},
    {2, 3, { /* GARDEN */
        "rrrrrrrrr_rrrjrr__Jrrrrrrrrrrrrrrrrrrrrrrjrrrrjrrrbrrrrrrjrrrr_rrjrrrrrrrrpjrrrrrrrjrrrr"
        "rrrjrrrrrrrjrrrjrrrrjrrrrrrrrrrprrrrrrjrrrrprrrrrrrrrrrrrjrrrrprrrprrrrrrrrrrrrrrrjrrrrr"
        "rrprrprrjrrrrrrjrrrrrrrrrr",
        "rrrrrrrrrrrrjrrrrrrrrrrrrrrrrjrrrrrrjrrrrrjrrrbrrrrrrjrrrrrjrrrrrrrrrprjrrrrrrrjrrrrrrjr"
        "rrrrrrrjrrrr_rrjrrrrrrrrrprrrrrrrrrrpbrrrrrrrrrrrrrrrrjprprrrprrrrrrrrrrrrrrrjrrrrrrrpbr"
        "rrprjrrrrrrrrrrrrrrrr"
    }},
    {3, 23, { /* LONDON */
        "rrrrrrrrrrrrrrbrrrrrjrrrrrrjrrjrrrrjrrrrrrrjrrrrrrjrrrrrjrrrrrrjrrrjrrrrrjrrrrrprjrrrrrr"
        "rrjrrrrrrrrrrbrrrrjrrrrrjrrrrrjr_rrrrrrjrrjrrrrrjrrrrjrrrrrrrrjrrrrrbrrrrrjrrjrrrrrjrrJr"
        "rrrrrrrrrrrrjrrrrrrrrrjrrrjrrrrjrrrrjrrrrr",
        "rrrrrrrrrrrrrjprprrrjrrrrrrjrrrjrrrjrrrrrrrrjrrrrrjrrrrrjrrrrrrjrrjrrrrjrrrrrrrbrr_rrrrr"
        "rrjprrrrrrrrbprrrrjrrrjrrrrrrrrbprrprrrjrrjrrrrrjrrrrjrrrrrrrrrJrrrrrbprrrrpbrrrrrrpjrr_"
        "r_rrrrrrrrrrrrrrrjrrrjrrrrjrrrrjrrrrr"
    }},
    {23, 4, { /* TOWER */
        "rrrrrjrrrrrjUjaUjaUjalllPmlllrlklllllkVkrukrVkrP_PplllrrrjrrrjrrujrVjlUjluP_llllPllPmlll"
        "llkukrVkrukru_luj_ejrrPre_lprrel_laj_P_PrmmllrrjrrrjrujlUjrVjlu_ruukllmjllllP_PPllll",
        "rrrrrjrrrrrjujraujaUjalllPmllklllklluuukrVkrVuePmrrrrrrrrrjujlUjlUjlulllllllaPmlkllllVkr"
        "ukrukrVuurrPapprjrjrrrrejujlUjlUjlu_rukllkmmllmml"
    }},
    {5, 6, { /* ROAD */
        "rrrrrrrrrrrbrprrrrrrjrrrrrrrrrrrrrjrUUUUUUurrrrrrrjrrrrrrrrrrrrrejrrrrrrrpnrrrrrrrrrrrrr"
        "rrrrrrrjrrrrjrrrjrrrrrrrrrrrrrrrrrjrrrrrpjrrrrejl_Pprjr__J__P_J__P_J___rrrjrrrjrrrrjrrjr"
        "rrrrrerjpPrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrjrrrrrrrrrjrrrrrrrrrrrpbrrprr",
        "rrrrrrrrrrpbpprrrrrrrrrpbrrrrbrprprjrUUUUurrrrrrrjpprrrrrrrrljrrrrrrrrrrrrrrrrrrrrrrrrjr"
        "rprrrkrrrrrrrrrrrrrrrrrrjrrprrpjrrrlJ_PPlj_J____BPrlPBppppnpprr_JPPrm_BPrrrrrrrrrrrrrrrr"
        "jrrperBpjrrrrrrrrrrrrrrpbprrrrrrrrrrrrrrpbprrrrrrrpprrrrrrrrrrpbpprr"
    }},
    {6, 7, { /* LAKE */
        "rrrrrrrrrrpbrrprprrrrrrrjrrrrrrrpbrrrrrrrrp_rr_jrrrrjrrrrrrrrprrrrrrrjrrrrrpjrrrrrpbrrrr"
        "rrrrrrpbrrprrjrrrrrrrprrrrrrjrrrrrrrprrprrrrrrjrrrrrrpjrrrrrpbrrrrjrrrpjrrrrrrrrrrjrrrrr"
        "rrprrrrrrrrrprrjrrrrrrrrrrrrrrrrrrrprrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrrrr"
        "rrrrrrrrrrrrrrrjrjrrrrrbrprrrrrrrprrrrrjrrrprprrrjrrrprjrrrrrrpbrrprrrrprrrrrrrrrrrrrrrr"
        "brrrrjrrrrrrrrrrrrrrrrrrrrrrrrrr",
        "rrrrrrrrrprpbpprrrrrprrpbpprrrpbpprrrrrrpbrrrrpbpprrrrrrprrrrpbpprrpbpprrrrrrprrrrrpbppr"
        "rPbrprprrrpbpprrrpbpprrrpbpprprrrrrrrrrrrpbpprrrpbprrjrrrprJppprrrrrrrrjrprrrrrprrrrrrrr"
        "rprjrrrrrrrrrrrrrrrrrrrprrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrjrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrr"
        "rr_rjjrrrrrpbpprrrrrrprrrrrrjrprprprrrjrrrrjrrrrjrrrrjrrrprjrr_rrrpbrrrppjprrrrrrrrrrrrr"
        "rrrrbprprrrrrrrrrrrrrbrrrrrr_rrrrrr"
    }},
    {7, 8, { /* MOUNTAIN */
        "rrrrrrrrjrrkrkJrrrkkkrrrrjrrrrrrjrrrrjrreerrrjrrrrrrjrrrrrrjrekrjk_kkkrre__j__kr_ek_kkJ_"
        "___J____jk_krJ___rjrrrrrrrjrrkerrrrrrJrrkrrrrrrrjrrjrre__jrrr_kjrrrrrjrrreeerjrrrkkjrrrr"
        "rjrrrrrrrrrjrrrrrrrjrrrrrrjrrrerjrrrjrrkrekrre",
        "rrrrrrrrrrrnpprrrrpBppprrrrrjrrrrrrrBppprrrrlnpppprrjpprrrrrrjrrrprrrrrrrrprjrrprjrpprrn"
        "ppprrrjrrrjrrrrrjrrprrrBppprrrrrrrnppprrrrrjrrrrrrrrnpprrrrnpppjrjrrrrrrBpppr"
    }},
    {8, 24, { /* BANK */
        "rrrrrrrrrrrrXX",
        "rrrrrrrrrrrrXX"
    }},
    {24, 8, { /* COFFR */
        "xxxxxxlPaJPmrrljrUujmVj",
        "xxxxxxPlnPlrarjrujmVj"
    }},
    {8, 24, { /* BANK */
        "rrrjrrrrrrrrrXX",
        "rrrjrrrrrrrrrXX"
    }},
    {24, 8, { /* COFFR */
        "xxxxxkllrpmrrllllxxxxxxxxklllrl_BPrrbmllllllllllllllllllllmmmbpPPmrmlklllr_lP_rrpprrrrrr"
        "rrpprrrrrrrrrrrrrrrrrrrrrrrrrrrppj_llPj_e_re_PPkrppl_jrljrujmVjlUuurrj_rrerXlr_Pmrrrrppj"
        "rrrPrrrpnppPnrrPlllllarrpprrrrrpprrrrrrrppPp___P______jrljUjmVk_Uuuklmmjrlrrrpbrrprllmmm"
        "lPal_PPlllka__klrkrujmVj",
        "xxxxxklr_mprllllXxxxxxxxxllmnll_llalallanPllllmPrrrrrrrrrrrrrrrrrrrrrrrrrrrrrrPrpeklPPre"
        "__________________________jrljujmVkr_uruuP_prj_rrerrrXxxxxxxxjrrl_pnmrrrrrrrbprlllllrrrr"
        "rrrrrrrrrrrrrrrrerPPle_______jrljrujmVkrVulmnlrrrpbrrrrrrlllllllajrPPl______klrkrujmVj"
    }},
    {8, 24, { /* BANK */
        "rrrjrrrrrpbrrprX",
        "rrpbpprrpbprrrxX"
    }},
    {24, 9, { /* COFFR */
        "xxxxxkPlrPPjrlrrpbrrmbmrlllrdxxxxxxxxjrlpmrrrlllljmmrrl_",
        "xxxxxkPaP__PBlrPrerrpbrl_lllldxxxxxxxjrrrmmrlllllnml"
    }},
    {9, 10, { /* PORT */
        "rrrrrrrrB_Ppjrr_J_ujmVnrUuujrrpbrrprrUUUjrrrB__eupPrrpjPPnrpprjrrrrrrrrrjrrUnrUjmVjmVuup"
        "rpprrrjerrrrl__lVuj__lVj_mBperrrlrrjrrrrrBlPPjrrp_JrmmjrrujmVujlVuunrUuujrrrrp_r_llp/___"
        "rrrrrpbpppppprrrrrrrrppppppppprrrrrrrrrrrrrrrrreee_eerrrrrjrrrr",
        "rrrrrrrrPBrnrujmVnrUuujrrrBppprrrUnrUujmVukrUrjrrrrjrlrmrrrrrrrrBprrruunrUjmVnrUuUprpppp"
        "reerrrBprllrarrrrlrjrrrrjrrrunrUjmVnrUujrrrprrrlemPm__emPPPrr________P______/rrrrrrrbppp"
        "pprrpppppppppppprrrrrrrrrrrrrrrrrrrrrpppppbrrrrrrrrr"
    }},
    {10, 11, { /* COUNTRY */
        "rrrrrrrrrrrpjrrrrrrrrrrprrrrjrprprrrrrrjrprrrrrrrrrrrrprrjrrrrjrrrrrpjrrrP_pjrprrrrrrrjr"
        "rrrrrprrrrrprrrBrrrrrrrrrrrrrrjrrrrrjrrrpjrrprrrrrrprrrrrjrrrrrrrrrrrrrrrpJrrrprrrrrrrpj"
        "rrrpprrrrrrrrrrjrrreJrrrrrpJrreJrrrrrrrrjrrrjrrrrjrrrrrr",
        "rrrrrrrrrrrpjrrrrrrrrrrprrrrrjprprrrrrrrjprprrrjrrprrrrrrrrrprjrrprrrpBppprrrjprrrrrrrBp"
        "pprpjrrrrrprprrpjrrprrrrrrrrrrrBpprrrjrprpjrrljmrprrprjrrrrrjrrrrrrrrrrrrrrrrjppprrrrrrr"
        "rpjrrrp_jrrrrrrrrrjrrrrjpprrrprBrrprrjprrrrjrrrrrrjrrrrrr"
    }},
    {11, 12, { /* OLYMPIA */
        "rrrrrrrrrrjrrrrr_reJprrjrrrrrjrrrrrrrrrrrrprnrrrpJrrrrrrrrrrrrrrkrrrrrrrrrrjrrmmrrrrrrrr"
        "rpJrrrPrrrrrrrrrBrrl_rrrrrrJrrrrrrrrrr_rrlrprrrjrl_Jrrprrrrrrrrrrrrreea_rjrrP_prrrjrrrrr"
        "rrprrrrrrjrrrprrrrrrrr",
        "rrrrrrrrrrrjrprjrrrrrrrrrjrrrrrrrrBpprprprBppprPePrrrrrrrrrrjrrprrrrrrrrBprrrrrrrrrrrmrr"
        "rrrrrBpprrPrrrrrrjrrrrrrrrjrrprprrjrrrjprprrrrrrrjrrprrrjrrrrBppreerrrrrrrprrrrrrjrrprrr"
        "rrrre"
    }},
    {13, 14, { /* DESERT */
        "rrrrrrrrrrjrrrjrpr__rprrrBrr__rrrrrrrrrrrrpBppBrrrp_jr_rrrrBrrrrrrrrrrrrrrrrrrrpJrjrrrlr"
        "mjrrjrrrrrrjrrrrjrrrrrrrrrrrjprjpl_r_rjrrrjrrrjrrrrrjrrrrpprrjrpprrrrrjrrrrjrrrrjrrrrrpr"
        "rrjrrrrjrrrrrjrrplr_jrlrrjrrrrrrrjrrrjrrrpprjrrrrrjrrrrrrjrrrrrjrrrjrel_rejr_Brrrrrpprrr",
        "rrrrrrrrrrrBpprjrprrrrrpjrrlrrrrrrrrrrrrrrBpprrrrrjrrrrrrBrrprrpJrerjrrrrpprrjrlrBrrrrBp"
        "pppjrrrrr_jrrrrjppprrrrrrrrrjrpjmerlrrrrjmeJrrljrrrrrrjrrprrjrrrrrrrrrjrrrBppprrjrrrrrpr"
        "rrBpprrjrrrrrrrBprrrlprrBppprrrrrjrrprjrrprrrrBprrrrrrrrjrrrrjrl_rrBrrBrrrrrjrrrrr"
    }},
    {14, 15, { /* NILE */
        "rrrrrrrrrrrjrrrrrrrrrrrjrrjrrrrrrrrrrrrrrrrrrrrrrrrrrrrjrrrjrrrjrrrjprrrrrrrrrrrrrrrrrrj"
        "rrrrrrJrrrrrrrrrrrrrrrrprprrrrjrrrrrrrrjrrrrrrpprrrrrrrrrrrrrrrrrrrrrrrrrrrrrr",
        "rrrrrrrrrrrBpprjpprrrrrrrrrpJrrrrrrrrrrrrrrrrrrrrrrrpprpJrrlrjrrrrrjrrrrjprrrrrrrrrrrrrr"
        "rrrrrrrrrjrrrrrrrrrrrrrrrrrprrrrrBpprrrrrrrBplrrrrrrrprrrrrrrrrrrrrrrrrrrrrrrrrrr_"
    }},
    {15, 16, { /* CAMPDES */
        "rrrrrrrrerjrrrrrrrrrjrperrkrrprrrrpJrrrrrrrrjrrrrrrrrrjrrprrpJrrrerrjrrjrrrrrrrrrrrrrrjr"
        "rreejrrr_ejprrrrjrrrrrjrrrrrrrjrrrrjrrrrp_rrrrpjrrrrrrrrrrrjrrrjrrrrjrprrrjrrrrjrrreerjr"
        "rrrrerjrrrrrrjrrrrrrjprrrrprrrrpJrrrrprjrlrlarrjrrrrrrerjrrrrrrrrjrrrrr",
        "rrrrrrrrrjpprrrrrrrrrjrpejrrle_eBepprrprjrprrrrrrBpprrrrrrrjrrrrrrjrrrerjrrrrrrrrrrrjrrp"
        "rrjrrprrjrrprBppr_pprrrrrrjrrrlPrrrjrrrpprrrrrrBppprrrrrrrrjrrprrrjrrprrjrrprrjrrrrkrrrr"
        "rrBprrrrerjrrrrrjrrrrrjrrprrrprrrrrrrrrrjrrprjrrprrrrrrrjrrprrjrrprrj"
    }},
    {16, 17, { /* PALACE */
        "llllllllllllll_el_mtXdddddxtddllllm_rrrrrrrrXddddxtlllllllllllmlkllllllllllmmlll_llllkll"
        "kllllkllllllllllmlllllllkllllllllmJllal_ajrl_a_jm___ajr_PPllrrreejrlJ_rl_mkpprrrrrlrpbrr"
        "pprrrrrjrrrpJ_rlrrlaarrrrrrrjrrrrrjUbllUVmnrrnrklllarjrrrejrrrruuuuuUrrrrrrrrrrrprrrrrrX"
        "xxxxx_llllldxxxxxxrprprxxxx__eerrrpbrrrperrrrrrrrPrP_Prrrrrrrrrrrrerjl_PPrrrr",
        "llllllllllllllaxtlaaldddddxtaalllla_arrrrrrrXdddxtllllllllllllmnmmllllllllmmllllmnmllkal"
        "kllllllm_rllmllllllmnmmlllllllklmml_rjrlJ____mJrrl_rrpl_lBprllllllrrjrprpbrrlrla_rrrrrrr"
        "pbpprjUblVUumnpppjklllaarrrBpprrrUnrUuUrrrrrrrrrrrrprrrrrrXxxxx__llllldxxxxxxrprprxxxx__"
        "rrrrrpbpprrrrrrrrrpprrjrrrrrrrrrrpBpPpl"
    }},
    {17, 18, { /* PIRATES */
        "rrrrrrrrkujmVjmVnrUujrljrrrrrrrjrujmVnrUuuullkllujmVnrUjmVujrunrUujmljrrpBrrrlJrrrrkllll"
        "lkllVnrUjmluUrjrurruujrrlJrrrrrrrrrrrrjrrrbprrpprxxxxxxx_PPjrppprPrXxxxxxxbll__l_Xxxxxxx"
        "d_lllldxxxxxbllr_lrrrprpjrrrr",
        "rrrrrrrrkunrUujmVnrrrBrpjpprrrrrkrruujmVnrUuulmnrujmVnrUjmVujrunrUujmlrrjpprrrUnrUjmlllk"
        "luuujmVuUrjuuuurjepprrrrrrrrrrpbrrppr_eep_ldxxxxxxx___J______________________xaPPrllP_xx"
        "xxxxx___lJlP_aldxxxxbllr___lrrprpJrrl"
    }},
    {18, 19, { /* PYRENEES */
        "rrrrrrrrrrrrjrrrrrrrrrrrrrrjrrrrrjrrrrrrlpkrerrrrrrrrrjrprrrrprjrrrrrrjrlerjrrrrrBrrrjrr"
        "jrrrrjrrrrrrrrrrrrrrrpJrrJrrrrrrrpprrrrrrrrerrjrrrrrjrrrrjrrlrrrrrrrrjpprrnre_J_rlkr_ppj"
        "rrjmmrrj__rrrr",
        "rrrrrrrrrrrrjrrprrrrrrrrjrrrjrrrrrBprppprrprrrrrjrrprrjrrrrrrprBppprrrrrrrjrrrrjrrrjrrjp"
        "ppr_rjrrrrrrrrrrrrrrrrrjrrprrrpppprrrrrrrrrjrrrrrrrrBpprrrpmnrrrrrjrpPnrJ_lrrj__kpmjrrer"
        "Bm"
    }},
    {19, 20, { /* CAMP */
        "rrrrrrrrrrrjrlrlbre_rjrrrrprrrjrrrrrrpbrrpjppbrpprrpbrrrrrrrjrrrrpjrrrrrrrjrplrrrrkrrrll"
        "rr_lrrrmpr_rlrrrrJrrrrJrrrrrrrrrrrrr",
        "rrrrrrrrrrrBppprPrpjrrrprrrBppprrrrrBprprrrrjrrrrrrrjrrrrrrrjrprprjrrrrrrrBprlrrrrmJrrrr"
        "rrmnprprprrrrpJrrprrrrjrrprrrBprrrrrkrrrrrr"
    }},
};
