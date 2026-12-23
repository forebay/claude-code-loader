// Run by a copy of node named claude: prints one JSON line holding its environment and what the proxy answered.
const baseUrl = process.env.ANTHROPIC_BASE_URL;
const token = process.env.ANTHROPIC_AUTH_TOKEN;
const request = { model: "claude-sonnet-4-5", max_tokens: 16, messages: [{ role: "user", content: "hi" }] };

async function asked(): Promise<{ status: number | null; reply: string }> {
  if (baseUrl === undefined) return { status: null, reply: "no ANTHROPIC_BASE_URL" };
  try {
    const response = await fetch(`${baseUrl}/v1/messages`, {
      method: "POST",
      headers: { "content-type": "application/json", authorization: `Bearer ${token}`, "anthropic-version": "2023-06-01" },
      body: JSON.stringify(request),
    });
    return { status: response.status, reply: await response.text() };
  } catch (error) {
    return { status: null, reply: String(error) };
  }
}

void asked().then((answer) => process.stdout.write(`${JSON.stringify({ environment: process.env, ...answer })}\n`));
