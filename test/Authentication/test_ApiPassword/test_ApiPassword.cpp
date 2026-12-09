#include <unity.h>

#include <ApiPassword.h>

#include "../../Mocks/MockPasswordHasher.h"
#include "../../Mocks/MockPasswordHashStore.h"

#include <memory>
#include <string>

namespace
{
    std::unique_ptr<MockPasswordHasher> hasher;
    std::unique_ptr<MockPasswordHashStore> store;
    std::unique_ptr<ApiPassword> apiPassword;
}

void setUp(void)
{
    hasher = std::make_unique<MockPasswordHasher>();
    store = std::make_unique<MockPasswordHashStore>();
    apiPassword = std::make_unique<ApiPassword>(*hasher, *store);
}

void tearDown(void)
{
    apiPassword.reset();
    store.reset();
    hasher.reset();
}

void IsSet_NothingStored_ReturnsFalse()
{
    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->IsSet());
}

void IsSet_AfterChange_ReturnsTrue()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->IsSet());
}

void Authorizes_NoPasswordSet_AcceptsEveryRequest()
{
    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->Authorizes(""));
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer anything"));
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Basic Zm9vOmJhcg=="));
}

void Authorizes_RightPassword_ReturnsTrue()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer s3cret"));
}

void Authorizes_WrongPassword_ReturnsFalse()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer s3creT"));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer s3cret2"));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer s3cre"));
}

void Authorizes_MissingHeader_ReturnsFalse()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->Authorizes(""));
}

void Authorizes_OtherScheme_ReturnsFalse()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Basic s3cret"));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("s3cret"));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearers3cret"));
}

void Authorizes_BearerWithoutPassword_ReturnsFalse()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer"));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer "));
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer \t "));
}

void Authorizes_SchemeIgnoresCase()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->Authorizes("bearer s3cret"));
    TEST_ASSERT_TRUE(apiPassword->Authorizes("BEARER s3cret"));
}

void Authorizes_IgnoresBlanksAroundSchemeAndPassword()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->Authorizes("  Bearer \t s3cret  "));
}

void Authorizes_PasswordWithSpacesInside_ReturnsTrue()
{
    // Arrange
    apiPassword->Change("correct horse battery staple");

    // Act & Assert
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer correct horse battery staple"));
}

void Change_StoresTheHashOfThePassword()
{
    // Act
    const auto status = apiPassword->Change("s3cret");

    // Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::NoError, status);
    TEST_ASSERT_TRUE(store->StoredHash.has_value());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(hasher->Hash("s3cret")->data(), store->StoredHash->data(), sizeof(PasswordHash));
}

void Change_ReplacesThePreviousPassword()
{
    // Arrange
    apiPassword->Change("old");

    // Act
    const auto status = apiPassword->Change("new");

    // Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::NoError, status);
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer old"));
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer new"));
}

void Change_LongestPassword_IsAccepted()
{
    // Arrange
    const std::string longest(ApiPassword::MaxLength, 'x');

    // Act
    const auto status = apiPassword->Change(longest);

    // Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::NoError, status);
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer " + longest));
}

void Change_InvalidPassword_KeepsThePreviousOne()
{
    // Arrange
    apiPassword->Change("s3cret");
    const std::string tooLong(ApiPassword::MaxLength + 1, 'x');

    // Act & Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change(""));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change(tooLong));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change(" s3cret"));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change("s3cret "));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change("s3\r\ncret"));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change("s3\tcret"));
    TEST_ASSERT_EQUAL(ChangePasswordStatus::InvalidPassword, apiPassword->Change("caf\xC3\xA9"));
    TEST_ASSERT_TRUE(apiPassword->Authorizes("Bearer s3cret"));
}

void Change_StoreFails_ReturnsFailedToStorePassword()
{
    // Arrange
    store->FailSaves = true;

    // Act
    const auto status = apiPassword->Change("s3cret");

    // Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::FailedToStorePassword, status);
    TEST_ASSERT_FALSE(apiPassword->IsSet());
}

void Change_HashingFails_ReturnsFailedToHashPassword()
{
    // Arrange
    hasher->FailHashing = true;

    // Act
    const auto status = apiPassword->Change("s3cret");

    // Assert
    TEST_ASSERT_EQUAL(ChangePasswordStatus::FailedToHashPassword, status);
    TEST_ASSERT_FALSE(apiPassword->IsSet());
}

void Authorizes_HashingFails_ReturnsFalse()
{
    // Arrange
    apiPassword->Change("s3cret");
    hasher->FailHashing = true;

    // Act & Assert
    TEST_ASSERT_FALSE(apiPassword->Authorizes("Bearer s3cret"));
}

void Authorizes_StoredHashCleared_AcceptsEveryRequestAgain()
{
    // Arrange
    apiPassword->Change("s3cret");

    // Act
    store->StoredHash.reset();

    // Assert
    TEST_ASSERT_FALSE(apiPassword->IsSet());
    TEST_ASSERT_TRUE(apiPassword->Authorizes(""));
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(IsSet_NothingStored_ReturnsFalse);
    RUN_TEST(IsSet_AfterChange_ReturnsTrue);
    RUN_TEST(Authorizes_NoPasswordSet_AcceptsEveryRequest);
    RUN_TEST(Authorizes_RightPassword_ReturnsTrue);
    RUN_TEST(Authorizes_WrongPassword_ReturnsFalse);
    RUN_TEST(Authorizes_MissingHeader_ReturnsFalse);
    RUN_TEST(Authorizes_OtherScheme_ReturnsFalse);
    RUN_TEST(Authorizes_BearerWithoutPassword_ReturnsFalse);
    RUN_TEST(Authorizes_SchemeIgnoresCase);
    RUN_TEST(Authorizes_IgnoresBlanksAroundSchemeAndPassword);
    RUN_TEST(Authorizes_PasswordWithSpacesInside_ReturnsTrue);
    RUN_TEST(Change_StoresTheHashOfThePassword);
    RUN_TEST(Change_ReplacesThePreviousPassword);
    RUN_TEST(Change_LongestPassword_IsAccepted);
    RUN_TEST(Change_InvalidPassword_KeepsThePreviousOne);
    RUN_TEST(Change_StoreFails_ReturnsFailedToStorePassword);
    RUN_TEST(Change_HashingFails_ReturnsFailedToHashPassword);
    RUN_TEST(Authorizes_HashingFails_ReturnsFalse);
    RUN_TEST(Authorizes_StoredHashCleared_AcceptsEveryRequestAgain);

    return UNITY_END();
}
