#ifndef EU3_TEST_MOCK_HT66F2370_H
#define EU3_TEST_MOCK_HT66F2370_H

/* Host-only SFR facade. The real device header is unchanged.
 * UART reads use a two-byte FIFO and independent pending-request latches.
 * Other registers are placeholders; ADC/EEPROM/timing are not emulated.
 */
#define DEFINE_ISR(name, vector) void name(void)
#define _clrwdt() ((void)0)
#define _nop() ((void)0)
#define MOCK_SFR_LIST(X) \
    X(_adbz) \
    X(_brg1) \
    X(_brg2) \
    X(_eeah) \
    X(_eeal) \
    X(_eec) \
    X(_eed) \
    X(_emi) \
    X(_hircc) \
    X(_hircf) \
    X(_lvdc) \
    X(_lvrc) \
    X(_mf0e) \
    X(_mf5e) \
    X(_mp1l) \
    X(_mp1h) \
    X(_pa) \
    X(_pa1) \
    X(_pa3) \
    X(_pa4) \
    X(_pac) \
    X(_papu) \
    X(_pawu) \
    X(_pb) \
    X(_pbc) \
    X(_pbpu) \
    X(_pbs0) \
    X(_pc) \
    X(_pcc) \
    X(_pcpu) \
    X(_pd) \
    X(_pdc) \
    X(_pdpu) \
    X(_pds0) \
    X(_pe) \
    X(_pe2) \
    X(_pe3) \
    X(_pe4) \
    X(_pec) \
    X(_pepu) \
    X(_pf) \
    X(_pf0) \
    X(_pf1) \
    X(_pf2) \
    X(_pf3) \
    X(_pfc) \
    X(_pfc2) \
    X(_pfc3) \
    X(_pfpu) \
    X(_pfpu6) \
    X(_pfs1) \
    X(_pg) \
    X(_pg7) \
    X(_pgc) \
    X(_pgpu) \
    X(_pgs0) \
    X(_ph) \
    X(_phc) \
    X(_phpu) \
    X(_phs0) \
    X(_rd) \
    X(_rden) \
    X(_rstc) \
    X(_rx1ps) \
    X(_rx2ps) \
    X(_sadc0) \
    X(_sadc1) \
    X(_sadc2) \
    X(_sadoh) \
    X(_sadol) \
    X(_scc) \
    X(_start) \
    X(_stm0ae) \
    X(_stm0af) \
    X(_stm0ah) \
    X(_stm0al) \
    X(_stm0c0) \
    X(_stm0c1) \
    X(_txif1) \
    X(_txif2) \
    X(_u1cr1) \
    X(_u1cr2) \
    X(_u2cr1) \
    X(_u2cr2) \
    X(_ur1e) \
    X(_ur2e) \
    X(_wdtc) \
    X(_wr) \
    X(_wren)
#define MOCK_DECLARE(name) extern volatile unsigned char mock_reg##name;
MOCK_SFR_LIST(MOCK_DECLARE)
#undef MOCK_DECLARE
/* Prefix host symbols: the MCU bit name _start collides with C runtime startup. */
#define _adbz mock_reg_adbz
#define _brg1 mock_reg_brg1
#define _brg2 mock_reg_brg2
#define _eeah mock_reg_eeah
#define _eeal mock_reg_eeal
#define _eec mock_reg_eec
#define _eed mock_reg_eed
#define _emi mock_reg_emi
#define _hircc mock_reg_hircc
#define _hircf mock_reg_hircf
#define _lvdc mock_reg_lvdc
#define _lvrc mock_reg_lvrc
#define _mf0e mock_reg_mf0e
#define _mf5e mock_reg_mf5e
#define _mp1l mock_reg_mp1l
#define _mp1h mock_reg_mp1h
#define _pa mock_reg_pa
#define _pa1 mock_reg_pa1
#define _pa3 mock_reg_pa3
#define _pa4 mock_reg_pa4
#define _pac mock_reg_pac
#define _papu mock_reg_papu
#define _pawu mock_reg_pawu
#define _pb mock_reg_pb
#define _pbc mock_reg_pbc
#define _pbpu mock_reg_pbpu
#define _pbs0 mock_reg_pbs0
#define _pc mock_reg_pc
#define _pcc mock_reg_pcc
#define _pcpu mock_reg_pcpu
#define _pd mock_reg_pd
#define _pdc mock_reg_pdc
#define _pdpu mock_reg_pdpu
#define _pds0 mock_reg_pds0
#define _pe mock_reg_pe
#define _pe2 mock_reg_pe2
#define _pe3 mock_reg_pe3
#define _pe4 mock_reg_pe4
#define _pec mock_reg_pec
#define _pepu mock_reg_pepu
#define _pf mock_reg_pf
#define _pf0 mock_reg_pf0
#define _pf1 mock_reg_pf1
#define _pf2 mock_reg_pf2
#define _pf3 mock_reg_pf3
#define _pfc mock_reg_pfc
#define _pfc2 mock_reg_pfc2
#define _pfc3 mock_reg_pfc3
#define _pfpu mock_reg_pfpu
#define _pfpu6 mock_reg_pfpu6
#define _pfs1 mock_reg_pfs1
#define _pg mock_reg_pg
#define _pg7 mock_reg_pg7
#define _pgc mock_reg_pgc
#define _pgpu mock_reg_pgpu
#define _pgs0 mock_reg_pgs0
#define _ph mock_reg_ph
#define _phc mock_reg_phc
#define _phpu mock_reg_phpu
#define _phs0 mock_reg_phs0
#define _rd mock_reg_rd
#define _rden mock_reg_rden
#define _rstc mock_reg_rstc
#define _rx1ps mock_reg_rx1ps
#define _rx2ps mock_reg_rx2ps
#define _sadc0 mock_reg_sadc0
#define _sadc1 mock_reg_sadc1
#define _sadc2 mock_reg_sadc2
#define _sadoh mock_reg_sadoh
#define _sadol mock_reg_sadol
#define _scc mock_reg_scc
#define _start mock_reg_start
#define _stm0ae mock_reg_stm0ae
#define _stm0af mock_reg_stm0af
#define _stm0ah mock_reg_stm0ah
#define _stm0al mock_reg_stm0al
#define _stm0c0 mock_reg_stm0c0
#define _stm0c1 mock_reg_stm0c1
#define _txif1 mock_reg_txif1
#define _txif2 mock_reg_txif2
#define _u1cr1 mock_reg_u1cr1
#define _u1cr2 mock_reg_u1cr2
#define _u2cr1 mock_reg_u2cr1
#define _u2cr2 mock_reg_u2cr2
#define _ur1e mock_reg_ur1e
#define _ur2e mock_reg_ur2e
#define _wdtc mock_reg_wdtc
#define _wr mock_reg_wr
#define _wren mock_reg_wren

extern volatile unsigned char mock_ur1f;
unsigned char mock_rx_ready(unsigned char channel);
unsigned char mock_uart_status(unsigned char channel);
volatile unsigned char *mock_uart_data(unsigned char channel);
volatile unsigned char *mock_uart_receiver(unsigned char channel);
volatile unsigned char *mock_uart2_request(void);
#define _ur1f mock_ur1f
#define _ur2f (*mock_uart2_request())
#define _rxif1 mock_rx_ready(1)
#define _rxif2 mock_rx_ready(2)
#define _u1sr mock_uart_status(1)
#define _u2sr mock_uart_status(2)
#define _txr_rxr1 (*mock_uart_data(1))
#define _txr_rxr2 (*mock_uart_data(2))
#define _rxen1 (*mock_uart_receiver(1))
#define _rxen2 (*mock_uart_receiver(2))
#endif
