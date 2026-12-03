/* SIUL2 register protection, supplementing NXP's MPC5744P.h for header2svd.py.
 *
 * MPC5744P.h has no types for the SIUL2 register protection areas. NXP's
 * SIUL_RegisterProtection example declares them in its main.c; they are
 * restated here in the header's typedef style so the generated SVD (and the
 * mpc5744p PAC) has them as peripherals:
 *
 *   SIUL2_REGLOCK    0xFFFC2000  mirror of SIUL2: a write also sets the soft lock
 *   SIUL2_LOCKBITS   0xFFFC3800  Set Soft Lock Bit registers, one per 4 bytes
 *   SIUL2_GLOBALLOCK 0xFFFC3FFC  Global Configuration Register (hard lock)
 */

typedef union SIUL2_GLOBALLOCK_GCR_union_tag { /* Global Configuration Register */
  vuint32_t R;
  struct {
    vuint32_t HLB:1;                   /* Hard Lock Bit */
    vuint32_t  :7;
    vuint32_t UAA:1;                   /* User Access Allowed. */
    vuint32_t  :23;
  } B;
} SIUL2_GLOBALLOCK_GCR_tag;

struct SIUL2_GLOBALLOCK_tag {
  SIUL2_GLOBALLOCK_GCR_tag GCR;        /* Global Configuration Register */
};

typedef union SIUL2_LOCKBITS_SSLB_union_tag { /* Set Soft Lock Bit Registers */
  vuint8_t R;
  struct {
    vuint8_t WE0:1;                    /* Write Enable Bits */
    vuint8_t WE1:1;
    vuint8_t WE2:1;
    vuint8_t WE3:1;
    vuint8_t SLB0:1;                   /* Soft Lock Bits */
    vuint8_t SLB1:1;
    vuint8_t SLB2:1;
    vuint8_t SLB3:1;
  } B;
} SIUL2_LOCKBITS_SSLB_tag;

struct SIUL2_LOCKBITS_tag {
  SIUL2_LOCKBITS_SSLB_tag SSLB[1535];  /* Set Soft Lock Bit Registers */
};

#define SIUL2_REGLOCK    (*(volatile struct SIUL2_tag *)            0xFFFC2000UL)
#define SIUL2_LOCKBITS   (*(volatile struct SIUL2_LOCKBITS_tag *)   0xFFFC3800UL)
#define SIUL2_GLOBALLOCK (*(volatile struct SIUL2_GLOBALLOCK_tag *) 0xFFFC3FFCUL)
