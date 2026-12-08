#include <unity.h>
#include <WifiNetworkList.h>

#include <string>

void setUp(void) {}
void tearDown(void) {}

namespace
{
    // "name:rssi" entries, strongest first, e.g. "b:-40,a:-70"
    std::string Describe(const WifiNetworkList& list)
    {
        std::string text;
        for (const WifiNetwork& network : list)
        {
            if (!text.empty())
                text += ',';
            text += network.Ssid;
            text += ':';
            text += std::to_string(network.Rssi);
        }
        return text;
    }
}

void Add_SortsStrongestFirst()
{
    WifiNetworkList list;
    list.Add("a", -70, true);
    list.Add("b", -40, true);
    list.Add("c", -55, false);

    TEST_ASSERT_EQUAL_STRING("b:-40,c:-55,a:-70", Describe(list).c_str());
}

void Add_EqualSignal_KeepsScanOrder()
{
    WifiNetworkList list;
    list.Add("a", -60, true);
    list.Add("b", -60, true);

    TEST_ASSERT_EQUAL_STRING("a:-60,b:-60", Describe(list).c_str());
}

void Add_SameName_KeepsStrongestAccessPoint()
{
    WifiNetworkList list;
    list.Add("home", -80, true);
    list.Add("other", -60, true);
    list.Add("home", -50, false);
    list.Add("home", -90, true);

    TEST_ASSERT_EQUAL_STRING("home:-50,other:-60", Describe(list).c_str());
    TEST_ASSERT_FALSE(list.begin()->Secured); // Details of the strongest one
}

void Add_HiddenNetwork_IsSkipped()
{
    WifiNetworkList list;
    list.Add("", -40, true);

    TEST_ASSERT_EQUAL(0, list.Count());
}

void Add_LongestValidName_IsKept()
{
    const std::string name(32, 'x');
    WifiNetworkList list;
    list.Add(name, -40, true);
    list.Add(name + "y", -40, true); // Not a valid name

    TEST_ASSERT_EQUAL(1, list.Count());
    TEST_ASSERT_EQUAL_STRING(name.c_str(), list.begin()->Ssid);
}

void Add_WhenFull_KeepsStrongest()
{
    WifiNetworkList list;
    for (size_t i = 0; i < WifiNetworkList::Capacity; ++i)
        list.Add(("n" + std::to_string(i)).c_str(), (int8_t)(-50 - (int)i), true);

    list.Add("weakest", -99, true);
    TEST_ASSERT_EQUAL(WifiNetworkList::Capacity, list.Count());
    TEST_ASSERT_EQUAL_STRING("n15", (list.end() - 1)->Ssid);

    list.Add("strong", -30, true);
    TEST_ASSERT_EQUAL(WifiNetworkList::Capacity, list.Count());
    TEST_ASSERT_EQUAL_STRING("strong", list.begin()->Ssid);
    TEST_ASSERT_EQUAL_STRING("n14", (list.end() - 1)->Ssid);
}

void Add_WhenFull_StrongerDuplicateDoesNotDropAnother()
{
    WifiNetworkList list;
    for (size_t i = 0; i < WifiNetworkList::Capacity; ++i)
        list.Add(("n" + std::to_string(i)).c_str(), (int8_t)(-50 - (int)i), true);

    list.Add("n15", -20, true);

    TEST_ASSERT_EQUAL(WifiNetworkList::Capacity, list.Count());
    TEST_ASSERT_EQUAL_STRING("n15", list.begin()->Ssid);
    TEST_ASSERT_EQUAL_STRING("n14", (list.end() - 1)->Ssid);
}

void Clear_EmptiesList()
{
    WifiNetworkList list;
    list.Add("a", -40, true);
    list.Clear();

    TEST_ASSERT_EQUAL(0, list.Count());
    TEST_ASSERT_TRUE(list.begin() == list.end());
}

int main(int argc, char** argv)
{
    UNITY_BEGIN();

    RUN_TEST(Add_SortsStrongestFirst);
    RUN_TEST(Add_EqualSignal_KeepsScanOrder);
    RUN_TEST(Add_SameName_KeepsStrongestAccessPoint);
    RUN_TEST(Add_HiddenNetwork_IsSkipped);
    RUN_TEST(Add_LongestValidName_IsKept);
    RUN_TEST(Add_WhenFull_KeepsStrongest);
    RUN_TEST(Add_WhenFull_StrongerDuplicateDoesNotDropAnother);
    RUN_TEST(Clear_EmptiesList);

    return UNITY_END();
}
