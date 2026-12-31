#include <gtest/gtest.h>

#include <string>
#include <vector>

#include <nel/misc/common.h>
#include <nel/misc/path.h>
#include <nel/web/curl_certificates.h>
#include <nel/web/json_fetcher.h>

using std::string;

using namespace NLWEB;

namespace {

bool onlyRyzom(const string &host)
{
	return host == "api.ryzom.com" || host == "app.ryzom.com";
}

/// The normalized address, or "(refused)"
string checked(const string &url)
{
	string host, normalized, error;
	if (!CJsonFetcher::checkUrl(url, host, normalized, error))
	{
		EXPECT_FALSE(error.empty()) << url;
		EXPECT_EQ("", host) << url;
		return "(refused)";
	}
	return normalized;
}

string hostOf(const string &url)
{
	string host, normalized, error;
	CJsonFetcher::checkUrl(url, host, normalized, error);
	return host;
}

} // namespace

TEST(CUTWebJsonFetcher, addressesThatAreTaken)
{
	EXPECT_EQ("https://api.ryzom.com/", checked("https://api.ryzom.com"));
	EXPECT_EQ("https://api.ryzom.com/", checked("https://api.ryzom.com/"));
	EXPECT_EQ("https://api.ryzom.com/api/v1/data/maps?lang=fr&a=b%20c", checked("https://api.ryzom.com/api/v1/data/maps?lang=fr&a=b%20c"));
	EXPECT_EQ("https://api.ryzom.com/?a=1", checked("https://api.ryzom.com?a=1"));
	EXPECT_EQ("https://api.ryzom.com/A/B.json", checked("HTTPS://API.Ryzom.COM/A/B.json"));
	EXPECT_EQ("api.ryzom.com", hostOf("HTTPS://API.Ryzom.COM/A/B.json"));
	EXPECT_EQ("a-b.c0.d", hostOf("https://a-b.c0.d/x"));
}

// Each of them is read by some program as another host, another protocol or another request than it looks like
TEST(CUTWebJsonFetcher, addressesThatAreRefused)
{
	const char *bad[] = {
		"", "api.ryzom.com", "http://api.ryzom.com/", "ftp://api.ryzom.com/", "file:///etc/passwd", "//api.ryzom.com/", "https:/api.ryzom.com/",
		"https:api.ryzom.com", "https://", "https:///x", "https://?x", " https://api.ryzom.com/", "https://api.ryzom.com/ ",
		// another host behind the trusted one
		"https://api.ryzom.com@evil.example/", "https://api.ryzom.com:x@evil.example/", "https://evil.example\\@api.ryzom.com/",
		"https://api.ryzom.com\\.evil.example/", "https://evil.example#@api.ryzom.com/", "https://api.ryzom.com%2eevil.example/",
		"https://api.ryzom.com%00.evil.example/", "https://api.ryzom.com,evil.example/", "https://api.ryzom.com;evil.example/",
		// port, IP v6, dots
		"https://api.ryzom.com:443/", "https://api.ryzom.com:8443/", "https://[::1]/", "https://.api.ryzom.com/", "https://api.ryzom.com./",
		"https://api..ryzom.com/", "https://-api.ryzom.com/", "https://api_ryzom.com/",
		// characters
		"https://api.ryzom.com/a b", "https://api.ryzom.com/a\tb", "https://api.ryzom.com/a\r\nHost: evil.example", "https://api.ryzom.com/a\\b",
		"https://api.ryzom.com/a#b", "https://api.ryzom.com/\"", "https://api.ryzom.com/<a>", "https://api.ryzom.com/{a}", "https://api.ryzom.com/a|b",
		"https://api.ryzom.com/\xC3\xA4", "https://\xD0\xB0pi.ryzom.com/", "https://api.ryzom.com/\x7F"
	};
	for (const char *url : bad)
		EXPECT_EQ("(refused)", checked(url)) << url;

	EXPECT_EQ("(refused)", checked(string("https://api.ryzom.com/a\0b", 25)));
	EXPECT_EQ("(refused)", checked(string("https://api.ryzom.com\0.evil.example/", 36)));
	EXPECT_NE("(refused)", checked("https://api.ryzom.com/" + string(2048 - 22, 'a')));
	EXPECT_EQ("(refused)", checked("https://api.ryzom.com/" + string(2048 - 21, 'a')));
}

TEST(CUTWebJsonFetcher, typeOfTheAnswer)
{
	EXPECT_TRUE(CJsonFetcher::isJsonContentType("application/json"));
	EXPECT_TRUE(CJsonFetcher::isJsonContentType("Application/JSON"));
	EXPECT_TRUE(CJsonFetcher::isJsonContentType("application/json; charset=utf-8"));
	EXPECT_TRUE(CJsonFetcher::isJsonContentType("application/json;charset=UTF-8"));
	EXPECT_TRUE(CJsonFetcher::isJsonContentType("application/json ; charset=utf-8"));

	const char *bad[] = { "", "text/html", "text/lua", "text/plain", "text/json", "application/javascript", "application/json5",
		"application/jsonp", "application/json+lua", "application/problem+json", "application/x-json", "text/html; application/json",
		" application/json", "application/octet-stream", "application/xml" };
	for (const char *type : bad)
		EXPECT_FALSE(CJsonFetcher::isJsonContentType(type)) << type;
}

TEST(CUTWebJsonFetcher, onlyAllowedHosts)
{
	string error;
	std::vector<CJsonFetcher::CAnswer> answers;

	CJsonFetcher closed(NULL);
	EXPECT_EQ(0u, closed.get("https://api.ryzom.com/", error));
	EXPECT_NE(string::npos, error.find("not allowed")) << error;

	CJsonFetcher fetcher(onlyRyzom);
	EXPECT_EQ(0u, fetcher.get("https://evil.example/", error));
	EXPECT_NE(string::npos, error.find("'evil.example' is not allowed")) << error;
	EXPECT_EQ(0u, fetcher.get("https://api.ryzom.com.evil.example/", error));
	EXPECT_EQ(0u, fetcher.get("https://evil.example/api.ryzom.com", error));
	EXPECT_EQ(0u, fetcher.get("https://xapi.ryzom.com/", error));
	EXPECT_EQ(0u, fetcher.get("http://api.ryzom.com/", error));
	EXPECT_EQ(0u, fetcher.getRequestCount());

	// nothing is sent before update(), and nothing after cancelAll()
	fetcher.setMaxRequests(1, 2);
	EXPECT_NE(0u, fetcher.get("https://API.ryzom.com/a", error)) << error;
	EXPECT_NE(0u, fetcher.get("https://app.ryzom.com/b", error)) << error;
	EXPECT_EQ(0u, fetcher.get("https://app.ryzom.com/c", error));
	EXPECT_NE(string::npos, error.find("too many requests")) << error;
	EXPECT_EQ(2u, fetcher.getRequestCount());
	fetcher.cancelAll();
	EXPECT_EQ(0u, fetcher.getRequestCount());
	fetcher.update(answers);
	EXPECT_TRUE(answers.empty());
}

// The tests below ask the real servers: run them by hand with --gtest_also_run_disabled_tests
class CUTWebJsonFetcherLive : public testing::Test
{
protected:
	CUTWebJsonFetcherLive() : m_Fetcher(onlyRyzom) { }

	void SetUp() override
	{
		const char *bundles[] = { "/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt", "cacert.pem" };
		for (const char *bundle : bundles)
		{
			if (NLMISC::CFile::fileExists(bundle))
			{
				CCurlCertificates::addCertificateFile(bundle);
				break;
			}
		}
	}

	CJsonFetcher::CAnswer ask(const string &url)
	{
		string error;
		const uint32 id = m_Fetcher.get(url, error);
		EXPECT_NE(0u, id) << error;
		std::vector<CJsonFetcher::CAnswer> answers;
		for (uint i = 0; i < 4000 && answers.empty(); ++i)
		{
			m_Fetcher.update(answers);
			NLMISC::nlSleep(10);
		}
		EXPECT_EQ(1u, answers.size());
		if (answers.empty())
			return CJsonFetcher::CAnswer();
		EXPECT_EQ(id, answers[0].Id);
		return answers[0];
	}

	CJsonFetcher m_Fetcher;
};

TEST_F(CUTWebJsonFetcherLive, DISABLED_json)
{
	const CJsonFetcher::CAnswer answer = ask("https://api.ryzom.com/api/v1/data");
	EXPECT_EQ(CJsonFetcher::Ok, answer.Result) << answer.Detail;
	EXPECT_EQ(200u, answer.Status);
	ASSERT_FALSE(answer.Text.empty());
	EXPECT_EQ('{', answer.Text[0]);
	std::cout << answer.Text.size() << " bytes: " << answer.Text.substr(0, 120) << std::endl;
}

TEST_F(CUTWebJsonFetcherLive, DISABLED_pageThatIsNoJson)
{
	const CJsonFetcher::CAnswer answer = ask("https://app.ryzom.com/");
	EXPECT_NE(CJsonFetcher::Ok, answer.Result);
	EXPECT_TRUE(answer.Text.empty());
	std::cout << "status " << answer.Status << ": " << answer.Detail << std::endl;
}

TEST_F(CUTWebJsonFetcherLive, DISABLED_missingPage)
{
	const CJsonFetcher::CAnswer answer = ask("https://api.ryzom.com/api/v1/data/no_such_table");
	EXPECT_EQ(CJsonFetcher::Status, answer.Result) << answer.Detail;
	EXPECT_EQ(404u, answer.Status);
	EXPECT_TRUE(answer.Text.empty());
}

// a redirection is an answer, not a way to another address
TEST_F(CUTWebJsonFetcherLive, DISABLED_redirection)
{
	const CJsonFetcher::CAnswer answer = ask("https://app.ryzom.com/app_arcc");
	EXPECT_EQ(CJsonFetcher::Status, answer.Result) << answer.Detail;
	EXPECT_EQ(301u, answer.Status);
	EXPECT_TRUE(answer.Text.empty());
}

TEST_F(CUTWebJsonFetcherLive, DISABLED_answerThatIsTooLarge)
{
	m_Fetcher.setLimits(64, 10, 30);
	const CJsonFetcher::CAnswer answer = ask("https://api.ryzom.com/api/v1/data");
	EXPECT_EQ(CJsonFetcher::TooLarge, answer.Result) << answer.Detail;
	EXPECT_TRUE(answer.Text.empty());
}

TEST_F(CUTWebJsonFetcherLive, DISABLED_severalAtOnce)
{
	string error;
	for (uint i = 0; i < 6; ++i)
		EXPECT_NE(0u, m_Fetcher.get("https://api.ryzom.com/api/v1/time", error)) << error;
	std::vector<CJsonFetcher::CAnswer> answers;
	for (uint i = 0; i < 4000 && answers.size() < 6; ++i)
	{
		m_Fetcher.update(answers);
		NLMISC::nlSleep(10);
	}
	ASSERT_EQ(6u, answers.size());
	for (const CJsonFetcher::CAnswer &answer : answers)
		EXPECT_EQ(CJsonFetcher::Ok, answer.Result) << answer.Detail;
}
