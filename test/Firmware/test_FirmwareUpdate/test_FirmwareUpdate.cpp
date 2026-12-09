#include <unity.h>

#include <FirmwareUpdate.h>

#include "../../Mocks/MockFirmwareWriter.h"

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

namespace
{
    std::unique_ptr<MockFirmwareWriter> writer;
    std::unique_ptr<FirmwareUpdate> update;

    std::vector<uint8_t> MakeAppImage(size_t size)
    {
        std::vector<uint8_t> image(size);
        for (size_t i = 0; i < size; i++)
            image[i] = static_cast<uint8_t>(i * 7);

        image[0] = FirmwareUpdate::ImageMagic;
        image[FirmwareUpdate::AppDescriptionOffset + 0] = 0x32;
        image[FirmwareUpdate::AppDescriptionOffset + 1] = 0x54;
        image[FirmwareUpdate::AppDescriptionOffset + 2] = 0xCD;
        image[FirmwareUpdate::AppDescriptionOffset + 3] = 0xAB;
        return image;
    }

    FirmwareUpdateStatus WriteInChunks(std::span<const uint8_t> image, size_t chunkSize)
    {
        FirmwareUpdateStatus status = FirmwareUpdateStatus::NoError;
        for (size_t offset = 0; offset < image.size(); offset += chunkSize)
            status = update->Write(image.subspan(offset, std::min(chunkSize, image.size() - offset)));

        return status;
    }
}

void setUp(void)
{
    writer = std::make_unique<MockFirmwareWriter>();
    update = std::make_unique<FirmwareUpdate>(*writer);
}

void tearDown(void)
{
    update.reset();
    writer.reset();
}

void Update_ValidImage_WritesItAndActivatesIt()
{
    // Arrange
    const auto image = MakeAppImage(5000);

    // Act
    const auto beginStatus = update->Begin(image.size());
    const auto writeStatus = WriteInChunks(image, 1024);
    const auto finishStatus = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, beginStatus);
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, writeStatus);
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, finishStatus);
    TEST_ASSERT_TRUE(writer->Written == image);
    TEST_ASSERT_TRUE(writer->Finished);
    TEST_ASSERT_TRUE(writer->Activated);
    TEST_ASSERT_EQUAL(0, writer->AbortCount);
}

void Update_HeaderSpreadOverTinyChunks_WritesTheWholeImage()
{
    // Arrange
    const auto image = MakeAppImage(100);
    update->Begin(image.size());

    // Act
    const auto writeStatus = WriteInChunks(image, 1);
    const auto finishStatus = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, writeStatus);
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, finishStatus);
    TEST_ASSERT_TRUE(writer->Written == image);
}

void Update_ImageOfExactlyTheHeader_IsAccepted()
{
    // Arrange
    const auto image = MakeAppImage(FirmwareUpdate::HeaderSize);
    update->Begin(image.size());

    // Act
    update->Write(image);
    const auto status = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, status);
    TEST_ASSERT_TRUE(writer->Written == image);
}

void Begin_EmptyImage_ReturnsEmptyImage()
{
    // Act
    const auto status = update->Begin(0);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::EmptyImage, status);
    TEST_ASSERT_FALSE(writer->Begun);
}

void Begin_ImageSmallerThanAHeader_ReturnsNotAnAppImage()
{
    // Act
    const auto status = update->Begin(FirmwareUpdate::HeaderSize - 1);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NotAnAppImage, status);
    TEST_ASSERT_FALSE(writer->Begun);
}

void Begin_NoUpdatePartition_ReturnsNoUpdatePartition()
{
    // Arrange
    writer->Capacity = 0;

    // Act
    const auto status = update->Begin(5000);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoUpdatePartition, status);
    TEST_ASSERT_FALSE(writer->Begun);
}

void Begin_ImageLargerThanThePartition_ReturnsImageTooLarge()
{
    // Arrange
    writer->Capacity = 4096;

    // Act
    const auto status = update->Begin(4097);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::ImageTooLarge, status);
    TEST_ASSERT_FALSE(writer->Begun);
}

void Begin_ImageFillingThePartition_IsAccepted()
{
    // Arrange
    writer->Capacity = 4096;

    // Act
    const auto status = update->Begin(4096);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NoError, status);
    TEST_ASSERT_TRUE(writer->Begun);
}

void Begin_WriterFails_ReturnsFailedToBegin()
{
    // Arrange
    writer->FailBegin = true;

    // Act
    const auto status = update->Begin(5000);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::FailedToBegin, status);
    TEST_ASSERT_EQUAL(0, writer->AbortCount);
}

void Write_WrongImageMagic_ReturnsNotAnAppImageAndAborts()
{
    // Arrange
    auto image = MakeAppImage(5000);
    image[0] = 0x00;
    update->Begin(image.size());

    // Act
    const auto status = update->Write(image);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NotAnAppImage, status);
    TEST_ASSERT_TRUE(writer->Written.empty());
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Write_MissingAppDescription_ReturnsNotAnAppImage()
{
    // Arrange
    auto image = MakeAppImage(5000);
    image[FirmwareUpdate::AppDescriptionOffset] = 0x00;
    update->Begin(image.size());

    // Act
    const auto status = WriteInChunks(image, 8);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NotAnAppImage, status);
    TEST_ASSERT_TRUE(writer->Written.empty());
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Write_MoreThanAnnounced_ReturnsSizeMismatchAndAborts()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    update->Begin(image.size() - 1);

    // Act
    const auto status = update->Write(image);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::SizeMismatch, status);
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Write_WriterFails_ReturnsFailedToWriteAndAborts()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    writer->FailWrites = true;
    update->Begin(image.size());

    // Act
    const auto status = update->Write(image);

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::FailedToWrite, status);
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Write_AfterAFailure_KeepsTheFirstFailureAndWritesNothing()
{
    // Arrange
    auto image = MakeAppImage(5000);
    image[0] = 0x00;
    update->Begin(image.size());
    update->Write(std::span<const uint8_t>(image).first(1000));

    // Act
    const auto writeStatus = update->Write(std::span<const uint8_t>(image).subspan(1000));
    const auto finishStatus = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NotAnAppImage, writeStatus);
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::NotAnAppImage, finishStatus);
    TEST_ASSERT_TRUE(writer->Written.empty());
    TEST_ASSERT_FALSE(writer->Finished);
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Finish_BeforeTheWholeImage_ReturnsSizeMismatchAndAborts()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    update->Begin(image.size());
    update->Write(std::span<const uint8_t>(image).first(4000));

    // Act
    const auto status = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::SizeMismatch, status);
    TEST_ASSERT_FALSE(writer->Finished);
    TEST_ASSERT_FALSE(writer->Activated);
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Finish_ImageFailsValidation_ReturnsInvalidImageWithoutActivating()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    writer->FailValidation = true;
    update->Begin(image.size());
    update->Write(image);

    // Act
    const auto status = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::InvalidImage, status);
    TEST_ASSERT_FALSE(writer->Activated);
    TEST_ASSERT_EQUAL(0, writer->AbortCount);
}

void Finish_ActivationFails_ReturnsFailedToActivate()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    writer->FailActivation = true;
    update->Begin(image.size());
    update->Write(image);

    // Act
    const auto status = update->Finish();

    // Assert
    TEST_ASSERT_EQUAL(FirmwareUpdateStatus::FailedToActivate, status);
    TEST_ASSERT_EQUAL(0, writer->AbortCount);
}

void Destructor_UnfinishedUpdate_Aborts()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    update->Begin(image.size());
    update->Write(std::span<const uint8_t>(image).first(1000));

    // Act
    update.reset();

    // Assert
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

void Destructor_FinishedUpdate_DoesNotAbort()
{
    // Arrange
    const auto image = MakeAppImage(5000);
    update->Begin(image.size());
    update->Write(image);
    update->Finish();

    // Act
    update.reset();

    // Assert
    TEST_ASSERT_EQUAL(0, writer->AbortCount);
}

void Destructor_FailedUpdate_DoesNotAbortAgain()
{
    // Arrange
    writer->FailWrites = true;
    const auto image = MakeAppImage(5000);
    update->Begin(image.size());
    update->Write(image);

    // Act
    update.reset();

    // Assert
    TEST_ASSERT_EQUAL(1, writer->AbortCount);
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Update_ValidImage_WritesItAndActivatesIt);
    RUN_TEST(Update_HeaderSpreadOverTinyChunks_WritesTheWholeImage);
    RUN_TEST(Update_ImageOfExactlyTheHeader_IsAccepted);
    RUN_TEST(Begin_EmptyImage_ReturnsEmptyImage);
    RUN_TEST(Begin_ImageSmallerThanAHeader_ReturnsNotAnAppImage);
    RUN_TEST(Begin_NoUpdatePartition_ReturnsNoUpdatePartition);
    RUN_TEST(Begin_ImageLargerThanThePartition_ReturnsImageTooLarge);
    RUN_TEST(Begin_ImageFillingThePartition_IsAccepted);
    RUN_TEST(Begin_WriterFails_ReturnsFailedToBegin);
    RUN_TEST(Write_WrongImageMagic_ReturnsNotAnAppImageAndAborts);
    RUN_TEST(Write_MissingAppDescription_ReturnsNotAnAppImage);
    RUN_TEST(Write_MoreThanAnnounced_ReturnsSizeMismatchAndAborts);
    RUN_TEST(Write_WriterFails_ReturnsFailedToWriteAndAborts);
    RUN_TEST(Write_AfterAFailure_KeepsTheFirstFailureAndWritesNothing);
    RUN_TEST(Finish_BeforeTheWholeImage_ReturnsSizeMismatchAndAborts);
    RUN_TEST(Finish_ImageFailsValidation_ReturnsInvalidImageWithoutActivating);
    RUN_TEST(Finish_ActivationFails_ReturnsFailedToActivate);
    RUN_TEST(Destructor_UnfinishedUpdate_Aborts);
    RUN_TEST(Destructor_FinishedUpdate_DoesNotAbort);
    RUN_TEST(Destructor_FailedUpdate_DoesNotAbortAgain);

    return UNITY_END();
}
