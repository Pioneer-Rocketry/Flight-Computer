/*
 * MS560702BA03.cpp
 *
 *  Created on: Oct 29, 2025
 *      Author: colin
 */

#include "Devices/SPI_Devices/W25Q128JV.h"

W25Q128JV::W25Q128JV(DataContainer* data, SPI_HandleTypeDef *spi, GPIO_TypeDef *port, uint16_t pin)
	: SPIDevice(data, spi, port, pin)
{
}

int W25Q128JV::init()
{
	if (writeSPI(W25Q128JV_ENABLE_RESET, nullptr, 0) != HAL_OK) {
		return -1;
	}

    if (writeSPI(W25Q128JV_RESET_DEVICE, nullptr, 0) != HAL_OK) {
		return -1;
	}

	delay_us(60); // Approximate reset time * 2

	// /* Flash Configuration */
	// uint8_t config[1];

	// // Status Register1 page 58, table 32
	// config[0]  = 0;
	// config[0] |= 0b0 	<< 7; // Status Register Protect (Read Only)
	// config[0] |= 0b0 	<< 6; // Sector Protect (Read Only)
	// config[0] |= 0b000 	<< 3; // Block Protect Bits
	// config[0] |= 0b0 	<< 2; // Top/Bottom Protect
	// config[0] |= 0b0 	<< 1; // Write Enable Latch (Read Only)
	// config[0] |= 0b0 	<< 0; // Write In Progress (Read Only)
	// writeSPI(W25Q128JV_WRITE_STATUS_REG_1, config);

	// // Status Register1 page 58, table 32
	// config[1]  = 0;
	// config[1] |= 0b0 	<< 7; // Suspend Status (Read Only)
	// config[1] |= 0b0 	<< 6; // Component Protect
	// config[1] |= 0b000 	<< 3; // Security Register Lock Bits
	// config[1] |= 0b0 	<< 2; // Reserved
	// config[1] |= 0b0 	<< 1; // Quad Enable (QE) Bit
	// config[1] |= 0b0 	<< 0; // Status Register Lock
	// writeSPI(W25Q128JV_WRITE_STATUS_REG_2, config);

	// // Status Register1 page 58, table 32
	// config[2]  = 0;
	// config[2] |= 0b0 	<< 7; // /HOLD - /RESET
	// config[2] |= 0b00 	<< 5; // Output Driver Strength
	// config[2] |= 0b0 	<< 4; // Reserved
	// config[2] |= 0b0 	<< 3; // Reserved
	// config[2] |= 0b0 	<< 2; // Write Protect Selection
	// config[2] |= 0b0 	<< 1; // Reserved
	// config[2] |= 0b0 	<< 0; // Reserved
	// writeSPI(W25Q128JV_WRITE_STATUS_REG_3, config);

	// HAL_Delay(10); // Wait for write to complete

	if (readManufacturer() != 0xef){
		//error, incorrect device
		return -1;
	}

	if (readDeviceID() != 0x17){
		//error, incorrect device
		return -1;
	}

	return 0;
}

uint64_t W25Q128JV::readUUID(){
    uint8_t data[12];
	uint64_t id = 0;

    if (readSPI(W25Q128JV_READ_UNIQUE_ID, data, 12) != HAL_OK) {
        return 0;
    }

	for (uint8_t i = 0; i < 8; i++){
		id = (id << 8) | data[4 + i];
	}

    return id;
}

uint8_t W25Q128JV::readManufacturer(){
    uint8_t data[5];
    if (readSPI(W25Q128JV_MANUFACTURER_DEVICE_ID, data, sizeof(data)) != HAL_OK) return 0;

    return data[3];
}

uint8_t W25Q128JV::readDeviceID(){
    uint8_t data[5];
    if (readSPI(W25Q128JV_MANUFACTURER_DEVICE_ID, data, sizeof(data)) != HAL_OK) return 0;

    return data[4];
}

int W25Q128JV::update(){
	return 0;
}

uint8_t W25Q128JV::readByte(uint32_t address){
	uint8_t data = 0;
	readData(address, &data, 1);

	return data;
}

// Caller keeps /CS low across the header and any following data.
HAL_StatusTypeDef W25Q128JV::sendAddress(uint8_t command, uint32_t address){
	uint8_t header[] = {command, static_cast<uint8_t>(address >> 16),
	                    static_cast<uint8_t>(address >> 8), static_cast<uint8_t>(address)};
	return writeSPIRaw(header, sizeof(header));
}

HAL_StatusTypeDef W25Q128JV::readData(uint32_t address, uint8_t* buffer, uint32_t length){
	if (length == 0) return HAL_OK;
	if (!buffer || address >= W25Q128JV_CAPACITY_BYTE || length > W25Q128JV_CAPACITY_BYTE - address) {
		return HAL_ERROR;
	}

	selectDevice();
	HAL_StatusTypeDef status = sendAddress(W25Q128JV_READ_DATA, address);
	// 03h has no dummy byte. Clock data straight into the destination.
	while (status == HAL_OK && length != 0) {
		uint16_t count = length > W25Q128JV_PAGE_SIZE ? W25Q128JV_PAGE_SIZE : length;
		status = HAL_SPI_Receive(spiHandler, buffer, count, 10);
		buffer += count;
		length -= count;
	}

	deselectDevice();

	return status; 
}

HAL_StatusTypeDef W25Q128JV::enableWrite(){
	HAL_StatusTypeDef status = writeSPI(W25Q128JV_WRITE_ENABLE, nullptr, 0);
	if (status != HAL_OK) return status;

	uint8_t sr1;
	status = readSPI(W25Q128JV_READ_STATUS_REG_1, &sr1, 1);
	if (status != HAL_OK) return status;
	return (sr1 & W25Q128JV_REG_1_WRITE_ENABLE_LATCH) ? HAL_OK : HAL_ERROR;
}

HAL_StatusTypeDef W25Q128JV::eraseSector(uint16_t sector){
	if (sector >= W25Q128JV_NUMBER_OF_SECTORS) return HAL_ERROR;
	HAL_StatusTypeDef status = enableWrite();
	if (status != HAL_OK) return status;

	selectDevice();
	status = sendAddress(W25Q128JV_SECTOR_ERASE_4KB, uint32_t(sector) * W25Q128JV_SECTOR_SIZE);
	deselectDevice();
	return status == HAL_OK ? waitForWrite(500) : status;
}

HAL_StatusTypeDef W25Q128JV::writePage(uint32_t page, uint8_t* pageData, uint16_t size){
	if (page >= W25Q128JV_PAGE_COUNT || !pageData || size == 0 || size > W25Q128JV_PAGE_SIZE) {
		return HAL_ERROR;
	}

	HAL_StatusTypeDef status = enableWrite();
	if (status != HAL_OK) return status;

	selectDevice();
	
	status = sendAddress(W25Q128JV_PAGE_PROGRAM, page * W25Q128JV_PAGE_SIZE);
	if (status == HAL_OK) status = writeSPIRaw(pageData, size);

	deselectDevice();

	return status == HAL_OK ? waitForWrite(10) : status;
}

HAL_StatusTypeDef W25Q128JV::waitForWrite(uint32_t timeoutMs){
	const uint32_t start = HAL_GetTick();
	do {
		uint8_t sr1;
		HAL_StatusTypeDef status = readSPI(W25Q128JV_READ_STATUS_REG_1, &sr1, 1);
		if (status != HAL_OK) return status;
		if (!(sr1 & W25Q128JV_REG_1_WRITE_IN_PROGRESS)) return HAL_OK;
		HAL_Delay(1);
	} while (HAL_GetTick() - start < timeoutMs);
	return HAL_TIMEOUT;
}

HAL_StatusTypeDef W25Q128JV::eraseChip(){
	HAL_StatusTypeDef status = enableWrite();
	if (status != HAL_OK) return status;

	status = writeSPI(W25Q128JV_CHIP_ERASE_1, nullptr, 0);
	return status == HAL_OK ? waitForWrite() : status;
}
