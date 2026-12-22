// The PCI bus allows communication with all peripherals connected to the motherboard

#include <stdint.h>
#include "io.h"
#include "pci.h"

/*
    The goal : read 2 bytes from a PCI device's configuration
    A device on the PCI bus has several coordinates:
    - bus    : there can be multiple daisy-chained PCI buses
    - slot   : the physical location on that bus (similar to a port number)
    - func   : a single chip can have multiple ports
    - offset : which register should i read
*/
uint16_t pciConfigReadWord(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint16_t tmp = 0;
    uint32_t address = ((uint32_t) bus << 16)  |
                       ((uint32_t) slot << 11) |
                       ((uint32_t) func << 8)  |
                               (offset & 0xFC) | 
                       ((uint32_t) 0x80000000);
    
    outl(CONFIG_ADDRESS, address);
    
    tmp = (uint16_t)((inl(CONFIG_DATA) >> ((offset & 2) * 8)) & 0xFFFF);
    return tmp;
}

// difference: returns 32 bits instead of 16
uint32_t pciConfigReadDword(uint8_t bus, uint8_t slot, uint8_t func, uint8_t offset) {
    uint32_t address = ((uint32_t) bus  << 16) |
                       ((uint32_t) slot << 11) |
                       ((uint32_t) func <<  8) |
                               (offset & 0xFC) |
                       ((uint32_t) 0x80000000);

    outl(CONFIG_ADDRESS, address);

    return inl(CONFIG_DATA);
}

// If an access configuration doesn't exist, we skip it
// this avoids having to manage hundreds of exceptions for those
uint16_t pciCheckVendor(uint8_t bus, uint8_t slot) {
    uint16_t vendor; // chip manufacturer
    uint16_t device; // which model

    if ((vendor = pciConfigReadWord(bus, slot, 0, 0)) != 0xFFFF) {
        device = pciConfigReadWord(bus, slot, 0, 2);
        // a remplir
    }
    return vendor;
}