import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
  title: "BlockCore Wallet",
  description: "Official Desktop Wallet for BlockCore",
};

export default function RootLayout({
  children,
}: Readonly<{
  children: React.ReactNode;
}>) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
