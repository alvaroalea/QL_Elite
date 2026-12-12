/* GENERADO por tools/gen_st_sfx.py. Efectos del ST para qlsound (ver src/sfx_st.c) */
#ifndef SFX_ST_H
#define SFX_ST_H

#define SFX_ST_KEYCLICK    0    /* FX_KEYCLICK: tecla (tono 100 con envolvente de caida) */
#define SFX_ST_LOCKED      1    /* FX_LOCKED: misil fijado (tono 50, 9 cuadros) */
#define SFX_ST_EXPLOSION   2    /* FX_EXPLOSION: ruido aleatorio, volumen de 15 a 1 cada 20 cuadros (6 s) */
#define SFX_ST_EXPLOSION2  3    /* FX_EXPLOSION con otra serie de ruido */
#define SFX_ST_LASER       4    /* FX_MULTI_LASER: disparo (envolvente en diente de sierra, tono que baja) */
#define SFX_ST_SHIELDS     5    /* FX_SHIELDS: impacto en los escudos (ruido de 0 a 24) */
#define SFX_ST_ALERT       6    /* FX_ALERT: alerta (tono que sube de 300 a 160) */
#define SFX_ST_ERROR       7    /* FX_ERROR: error (512 y 768) */
#define SFX_ST_ECM         8    /* FX_ECM: ECM (tono que oscila entre 100 y 200, 20 veces) */
#define SFX_ST_HIT         9    /* FX_HIT: nuestro laser alcanza una nave (ruido de 27 a 3) */
#define SFX_ST_SPACEJUMP   10    /* FX_SPACEJUMP: salto J (latigazo de tono y ruido, 3,3 s) */
#define SFX_ST_MISSILE     11    /* FX_MISSILE: lanzamiento de misil (ruido con un retumbo grave, 2 s) */
#define SFX_ST_HYPERSPACE  12    /* FX_WARP: hiperespacio (rampas con envolvente 5 s y ruido que se apaga 4,5 s) */
#define SFX_ST_CARGO       13    /* FX_CARGO: carga recogida (dos tonos que se apagan) */
#define SFX_ST_BOMB        14    /* FX_BANG + DO_BOMB: bomba de energia */
#define SFX_ST_TELETYPE    15    /* FX_TELETYPE: teletipo (tono 50 con envolvente de caida) */
#define SFX_ST_LAUNCH      16    /* FX_LAUNCH: despegue (motor del hangar, 4,68 s) */
#define SFX_ST_BEAM        17    /* UPDATE_BEAM_SOUND: laser de haz mantenido (bucle) */
#define SFX_ST_MILITARY    18    /* UPDATE_BEAM_SOUND: laser militar mantenido (bucle) */
#define SFX_ST_RCS         19    /* UPDATE_RCS_SOUND: propulsores al girar (bucle) */
#define SFX_ST_COUNT       20

extern const unsigned char *const sfx_st[SFX_ST_COUNT];
extern const unsigned short sfx_st_frames[SFX_ST_COUNT];   /* cuadros de 20 ms de cada efecto (0 = en bucle) */
#endif
